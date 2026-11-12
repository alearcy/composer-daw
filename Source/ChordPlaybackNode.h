#pragma once
#include "ChordPlayback.h"

// D06.2: included by the build-local Tracktion playback TU, like MidiStateChaseNode.h. It sits
// between the clip MIDI nodes and the track's chase node, gate and plugin chain, so the chords of
// Play via reach the instrument exactly like the notes of a part: the track's mute, solo, latency
// and MIDI gate apply. The notes carry their own source id, so the gate keeps them apart from the
// same pitch played by a part or a live input.
namespace tracktion::inline engine
{
class ComposerChordPlaybackNode final : public tracktion::graph::Node,
                                        public TracktionEngineNode
{
public:
    ComposerChordPlaybackNode (AudioTrack& t, std::unique_ptr<Node> in, ProcessState& ps,
                               std::shared_ptr<composer::chordPlayback::Slot> s)
        : TracktionEngineNode (ps), track (t), input (std::move (in)), slot (std::move (s)),
          state (composer::chordPlayback::stateFor (t.itemID.getRawID()))
    {
        // One source id per track for its whole life, so a rebuilt graph releases what the last one started.
        if (state->sourceID == 0) state->sourceID = createUniqueMPESourceID();
        sourceID = state->sourceID;
        setOptimisations ({tracktion::graph::ClearBuffers::no, tracktion::graph::AllocateAudioBuffer::no});
    }

    tracktion::graph::NodeProperties getNodeProperties() override
    {
        auto props = input->getNodeProperties();
        props.hasMidi = true;
        props.nodeID = static_cast<size_t> (track->itemID.getRawID());
        hash_combine (props.nodeID, 0xD06201u);
        return props;
    }

    std::vector<Node*> getDirectInputNodes() override { return { input.get() }; }
    bool isReadyToProcess() override { return input->hasProcessed(); }

    void prepareToPlay (const tracktion::graph::PlaybackInitialisationInfo&) override
    {
        preparedOutput.reserve (4096);
    }

    void process (ProcessContext& pc) override
    {
        SCOPED_REALTIME_CHECK
        const auto source = input->getProcessedOutput();
        setAudioOutput (input.get(), source.audio);
        auto& out = pc.buffers.midi;
        // Transfer preallocated storage on the first callback, as the D21 gate does.
        if (! prepared) { out.swapWith (preparedOutput); prepared = true; }
        out.clear();
        out.mergeFrom (source.midi);

        const auto* snapshot = composer::chordPlayback::acquire (*slot);
        auto& st = *state;
        // A track that plays no chords and holds none does nothing more.
        if (snapshot == nullptr && ! st.held.any())
        {
            composer::chordPlayback::release (*slot);
            st.wasPlaying = false;
            st.lastSerial = 0;
            return;
        }
        const bool playing = getPlayHead().isPlaying();
        const auto beats = getEditBeatRange();
        const auto seconds = getEditTimeRange().getLength().inSeconds();
        const auto serial = snapshot != nullptr ? snapshot->serial : 0u;
        const bool locate = ! getPlayHeadState().isContiguousWithPreviousBlock() || ! st.wasPlaying || serial != st.lastSerial;
        double from = beats.getStart().inBeats();
        const double to = beats.getEnd().inBeats();
        // Successive blocks meet exactly: a rounding gap between them must never skip an event.
        if (! locate && std::abs (from - st.lastEnd) < 1.0e-6) from = st.lastEnd;
        bool added = false;
        composer::chordPlayback::block (snapshot, st.held, playing, locate, from, to,
                                        [&] (int pitch, int velocity, double fraction)
        {
            const auto time = juce::jlimit (0.0, seconds, fraction * seconds);
            out.addMidiMessage (velocity > 0 ? juce::MidiMessage::noteOn (1, pitch, (juce::uint8) velocity)
                                             : juce::MidiMessage::noteOff (1, pitch),
                                time, sourceID);
            added = true;
        });
        composer::chordPlayback::release (*slot);
        st.wasPlaying = playing && snapshot != nullptr;
        st.lastSerial = serial;
        st.lastEnd = to;
        if (added && source.midi.isNotEmpty()) out.sortByTimestamp();
    }

private:
    juce::ReferenceCountedObjectPtr<AudioTrack> track;
    std::unique_ptr<Node> input;
    std::shared_ptr<composer::chordPlayback::Slot> slot;
    std::shared_ptr<composer::chordPlayback::TrackState> state;
    MidiMessageArray preparedOutput;
    MPESourceID sourceID = notMPE;
    bool prepared = false;
};
}
