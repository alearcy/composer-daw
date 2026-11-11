#pragma once
#include "MidiChaseState.h"

// D31: included by the build-local Tracktion playback TU, like TrackMidiMuteNode.h. It sits between
// the clip MIDI nodes and the track's plugin chain, so a hosted instrument or an external route
// receives the chased state before the notes that need it, and the pre-plugin D21 gate still owns
// scoped mute cleanup and pedal ownership.
namespace tracktion::inline engine
{
class ComposerMidiStateChaseNode final : public tracktion::graph::Node,
                                         public TracktionEngineNode
{
public:
    ComposerMidiStateChaseNode (AudioTrack& t, std::unique_ptr<Node> in, ProcessState& ps,
                                std::shared_ptr<composer::chase::Slot> s)
        : TracktionEngineNode (ps), track (t), input (std::move (in)), slot (std::move (s))
    {
        setOptimisations ({tracktion::graph::ClearBuffers::no, tracktion::graph::AllocateAudioBuffer::no});
    }

    tracktion::graph::NodeProperties getNodeProperties() override
    {
        auto props = input->getNodeProperties();
        props.hasMidi = true;
        props.nodeID = static_cast<size_t> (track->itemID.getRawID());
        hash_combine (props.nodeID, 0xD31001u);
        return props;
    }

    std::vector<Node*> getDirectInputNodes() override { return { input.get() }; }
    bool isReadyToProcess() override { return input->hasProcessed(); }

    void prepareToPlay (const tracktion::graph::PlaybackInitialisationInfo& info) override
    {
        // A replaced graph replays the state once, exactly like Tracktion's own MIDI nodes do.
        if (info.nodeGraphToReplace != nullptr)
            createMessagesForTime = findNodeWithID<ComposerMidiStateChaseNode> (*info.nodeGraphToReplace,
                                                                              getNodeProperties().nodeID) == nullptr;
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

        bool raced = false;
        const auto* snapshot = composer::chase::acquire (*slot, &raced);
        const auto editTime = getEditTimeRange();
        const auto startSeconds = editTime.isEmpty() ? 0.0 : editTime.getStart().inSeconds();
        // A stopped transport also reports start 0, so the at-zero locate fires on arriving there,
        // not on every parked block; starting playback is a playhead jump anyway.
        const bool atZero = startSeconds <= 0.00001;
        const bool locate = locatePending || createMessagesForTime
                         || ! getPlayHeadState().isContiguousWithPreviousBlock()
                         || (atZero && ! wasAtZero);
        createMessagesForTime = false;
        wasAtZero = atZero;
        // A publish racing the acquire leaves the locate for the next block, resolved at its start.
        locatePending = locate && raced;

        if (snapshot != nullptr && locate && source.midi.size() <= 2048)
            composer::chase::resolve (*snapshot, startSeconds, [&out] (const composer::chase::Event& event)
            {
                // Zero offset: the state has to reach the instrument before the notes the locate plays.
                out.addMidiMessage (composer::chase::messageFor (event), 0.0, MPESourceID());
            });

        composer::chase::release (*slot);
        out.mergeFrom (source.midi);
    }

private:
    juce::ReferenceCountedObjectPtr<AudioTrack> track;
    std::unique_ptr<Node> input;
    std::shared_ptr<composer::chase::Slot> slot;
    MidiMessageArray preparedOutput;
    bool prepared = false, createMessagesForTime = true, wasAtZero = false, locatePending = false;
};
}
