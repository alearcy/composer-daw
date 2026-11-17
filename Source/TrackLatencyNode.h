#pragma once
#include "TrackLatency.h"
#include "TrackKindNodes.h"

namespace tracktion::inline engine
{
// A positive offset uses Tracktion's audio/MIDI delay but is deliberately not compensated away.
// A negative offset declares extra latency without delaying this channel: native PDC delays its
// peers instead. Thus an advance remains causal for live input and never moves musical objects.
class ComposerTrackLatencyNode final : public tracktion::graph::Node
{
public:
    ComposerTrackLatencyNode(AudioTrack& track, std::unique_ptr<Node> source, double sampleRate)
        : input(std::move(source)), trackKey(&track), reading(std::make_shared<composer::latency::Reading>())
    {
        const double saved = static_cast<double>(track.state.getProperty("composerTimeOffsetMs", 0.0));
        const auto ms = std::isfinite(saved) ? juce::jlimit(-1000.0, 1000.0, saved) : 0.0;
        const auto samples = juce::roundToInt(ms * sampleRate / 1000.0);
        latencyAdjustment = -samples;
        if (samples > 0) input = makeNode<tracktion::graph::LatencyNode>(std::move(input), samples);
        setOptimisations({tracktion::graph::ClearBuffers::no, tracktion::graph::AllocateAudioBuffer::no});
    }
    tracktion::graph::NodeProperties getNodeProperties() override
    {
        auto props = input->getNodeProperties();
        props.latencyNumSamples += latencyAdjustment;
        hash_combine(props.nodeID, 0xD38001u);
        return props;
    }
    std::vector<Node*> getDirectInputNodes() override { return {input.get()}; }
    bool isReadyToProcess() override { return input->hasProcessed(); }
    void prepareToPlay(const tracktion::graph::PlaybackInitialisationInfo& info) override
    {
        // Count actual balancing LatencyNodes downstream, not downstream plugin processing time.
        // Sends can give one channel several output paths; report the largest balancing wait.
        preparedMidi.reserve(4096);
        std::unordered_map<Node*, int> memo;
        const auto visit = [&](auto&& self, Node* node) -> int
        {
            if (node == this) return 0;
            if (auto found = memo.find(node); found != memo.end()) return found->second;
            int result = -1;
            for (auto* child : node->getDirectInputNodes())
            {
                const auto below = self(self, child);
                if (below < 0) continue;
                // D100: the delay that aligns audio parts with the Plugin slot is within the channel, not a wait.
                auto delay = dynamic_cast<tracktion::graph::LatencyNode*>(node) && !dynamic_cast<ComposerAudioPartTapNode*>(child)
                    ? node->getNodeProperties().latencyNumSamples - child->getNodeProperties().latencyNumSamples : 0;
                // A downstream channel's deliberate delay is not a balancing wait.
                if (auto* manual = dynamic_cast<ComposerTrackLatencyNode*>(node); manual && manual->latencyAdjustment < 0)
                    delay += manual->latencyAdjustment;
                result = std::max(result, below + delay);
            }
            memo[node] = result;
            return result;
        };
        reading->wait.store(visit(visit, info.nodeGraph.rootNode.get()));
        composer::latency::Readings::instance().publish(trackKey, &info.nodeGraph, info.nodeGraphToReplace, reading);
    }
    void process(ProcessContext& pc) override
    {
        const auto source = input->getProcessedOutput();
        setAudioOutput(input.get(), source.audio);
        if (!prepared) { pc.buffers.midi.swapWith(preparedMidi); prepared = true; }
        pc.buffers.midi.copyFrom(source.midi);
    }
private:
    std::unique_ptr<Node> input;
    const void* trackKey;
    std::shared_ptr<composer::latency::Reading> reading;
    MidiMessageArray preparedMidi;
    bool prepared = false;
    int latencyAdjustment = 0;
};
}
