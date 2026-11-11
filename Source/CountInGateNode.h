#pragma once
#include "CountIn.h"

// Included by the build-local Tracktion playback TU, like TrackMidiMuteNode.h. It wraps each output
// device's mix before the click is summed in, so a count-in plays the click alone. Live playback only:
// renders never build it. No allocation, lock or I/O on the audio thread.
namespace tracktion::inline engine
{
class ComposerCountInGate final : public tracktion::graph::Node,
                                  public TracktionEngineNode
{
public:
    ComposerCountInGate (std::unique_ptr<Node> in, ProcessState& ps, double rate)
        : TracktionEngineNode (ps), input (std::move (in)), sampleRate (rate) {}

    tracktion::graph::NodeProperties getNodeProperties() override
    {
        auto props = input->getNodeProperties();
        hash_combine (props.nodeID, 0xC0117u);
        return props;
    }
    std::vector<Node*> getDirectInputNodes() override { return { input.get() }; }
    bool isReadyToProcess() override { return input->hasProcessed(); }
    void prepareToPlay (const tracktion::graph::PlaybackInitialisationInfo&) override
    {
        latencySeconds = input->getNodeProperties().latencyNumSamples / sampleRate;
        rampLength = std::max (1, static_cast<int> (sampleRate * 0.005));
        rampDone = rampLength;
        preparedMidi.reserve (4096);
    }
    void process (ProcessContext& pc) override
    {
        const auto source = input->getProcessedOutput();
        copy (pc.buffers.audio, source.audio);
        auto& out = pc.buffers.midi;
        // Transfer preallocated storage on the first callback, as the D21 gate does.
        if (! prepared) { out.swapWith (preparedMidi); prepared = true; }
        auto until = composer::countIn::silenceUntilSeconds.load (std::memory_order_relaxed);
        const auto editTime = getEditTimeRange();
        // The device hears the timeline late by the graph's latency, so the gate opens that much later.
        const auto silentSeconds = until + latencySeconds - (editTime.isEmpty() ? 0.0 : editTime.getStart().inSeconds());
        if (! std::isfinite (until) || editTime.isEmpty() || silentSeconds <= 0.0)
        {
            // Reached: the gate disarms itself, so later loop passes or a relocation play untouched. A newer
            // start written meanwhile by the message thread is kept.
            if (std::isfinite (until) && ! editTime.isEmpty())
                composer::countIn::silenceUntilSeconds.compare_exchange_strong (until, -std::numeric_limits<double>::infinity(),
                                                                                std::memory_order_relaxed);
            out.copyFrom (source.midi);
            fadeIn (pc.buffers.audio, 0);
            return;
        }
        const auto frames = pc.buffers.audio.getNumFrames();
        const auto silent = static_cast<choc::buffer::FrameCount> (juce::jlimit<double> (0.0, frames, std::ceil (silentSeconds * sampleRate)));
        if (silent > 0) pc.buffers.audio.getStart (silent).clear();
        // Whatever sounds at the start (a held note, a tail) fades in over 5 ms instead of stepping in.
        rampDone = 0;
        fadeIn (pc.buffers.audio, silent);
        // Only notes are silenced: controllers, programs and bends before the start still reach an external device.
        out.clear();
        for (const auto& m : source.midi)
            if (! (m.isNoteOn() && m.getTimeStamp() < silentSeconds)) out.add (m);
    }

private:
    template <typename View> void fadeIn (View& audio, choc::buffer::FrameCount from)
    {
        const auto frames = audio.getNumFrames();
        for (auto frame = from; frame < frames && rampDone < rampLength; ++frame, ++rampDone)
        {
            const auto gain = static_cast<float> (rampDone) / static_cast<float> (rampLength);
            for (choc::buffer::ChannelCount c = 0; c < audio.getNumChannels(); ++c) audio.getSample (c, frame) *= gain;
        }
    }
    std::unique_ptr<Node> input;
    int rampLength = 1, rampDone = 1;
    double sampleRate = 44100.0, latencySeconds = 0.0;
    MidiMessageArray preparedMidi;
    bool prepared = false;
};
}
