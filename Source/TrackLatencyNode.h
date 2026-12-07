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
        preparedMidi.reserve(4096);
        reading->wait.store(downstreamWait(info.nodeGraph));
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
    // Count actual balancing LatencyNodes downstream, not downstream plugin processing time.
    // Sends can give one channel several output paths; report the largest balancing wait.
    // F07: one pass over the graph gives every channel's wait (the longest path from the root, parents first);
    // each channel takes its own and leaves it, so a graph rebuild no longer walks the graph once per track.
    int downstreamWait(tracktion::graph::NodeGraph& graph)
    {
        thread_local struct { const void* graph = nullptr; std::unordered_map<const Node*, int> waits; } computed;
        if (computed.graph != &graph || !computed.waits.contains(this))
        {
            computed.graph = &graph;
            computed.waits.clear();
            std::unordered_map<const Node*, int> distance; // absent: not reachable from the root
            distance[graph.rootNode.get()] = 0;
            for (auto it = graph.orderedNodes.rbegin(); it != graph.orderedNodes.rend(); ++it) // outputs before inputs
            {
                auto* node = *it;
                const auto found = distance.find(node);
                if (found == distance.end()) continue;
                const auto here = found->second;
                if (auto* channel = dynamic_cast<ComposerTrackLatencyNode*>(node)) computed.waits[channel] = here;
                for (auto* child : node->getDirectInputNodes())
                {
                    // D100: the delay that aligns audio parts with the Plugin slot is within the channel, not a wait.
                    auto delay = dynamic_cast<tracktion::graph::LatencyNode*>(node) && !dynamic_cast<ComposerAudioPartTapNode*>(child)
                        ? node->getNodeProperties().latencyNumSamples - child->getNodeProperties().latencyNumSamples : 0;
                    // A downstream channel's deliberate delay is not a balancing wait.
                    if (auto* manual = dynamic_cast<ComposerTrackLatencyNode*>(node); manual && manual->latencyAdjustment < 0)
                        delay += manual->latencyAdjustment;
                    // A partial sum can be negative on a reachable path (a channel's deliberate delay above it).
                    if (const auto [it2, added] = distance.try_emplace(child, here + delay); !added)
                        it2->second = std::max(it2->second, here + delay);
                }
            }
        }
        const auto mine = computed.waits.find(this);
        if (mine == computed.waits.end()) return -1; // not reachable from the root
        const auto wait = mine->second;
        computed.waits.erase(mine);
        return wait;
    }

    std::unique_ptr<Node> input;
    const void* trackKey;
    std::shared_ptr<composer::latency::Reading> reading;
    MidiMessageArray preparedMidi;
    bool prepared = false;
    int latencyAdjustment = 0;
};
}
