#pragma once
#include "Transposition.h"

// D78: included by the build-local Tracktion playback TU, like ChordPlaybackNode.h. It sits after the chords of
// Play via and before the track's chase node, MIDI gate and plugin chain, so every note the instrument hears —
// parts, Play via chords, auditions and live input — sounds at its pitch plus the global offset at its start. An
// excluded track (or a project without transposition) gets no snapshot and passes MIDI unchanged; notes still held
// at their transposed pitch keep their note offs. The held notes pass from the node of a replaced graph to the new
// one (as the D21 gate's state), so a rebuild never strands a transposed note; a render graph starts with its own.
// No allocation, no lock on the audio thread.
namespace tracktion::inline engine
{
class ComposerTranspositionNode final : public tracktion::graph::Node,
                                        public TracktionEngineNode
{
public:
    ComposerTranspositionNode(AudioTrack& t, std::unique_ptr<Node> in, ProcessState& ps, std::shared_ptr<composer::transpose::Slot> s)
        : TracktionEngineNode(ps), track(t), input(std::move(in)), slot(std::move(s))
    {
        setOptimisations({tracktion::graph::ClearBuffers::no, tracktion::graph::AllocateAudioBuffer::no});
    }

    tracktion::graph::NodeProperties getNodeProperties() override
    {
        auto props = input->getNodeProperties();
        props.hasMidi = true;
        props.nodeID = static_cast<size_t>(track->itemID.getRawID());
        hash_combine(props.nodeID, 0xD78001u);
        return props;
    }

    std::vector<Node*> getDirectInputNodes() override { return { input.get() }; }
    bool isReadyToProcess() override { return input->hasProcessed(); }
    void prepareToPlay(const tracktion::graph::PlaybackInitialisationInfo& info) override
    {
        if (auto* old = findNodeWithIDIfNonZero<ComposerTranspositionNode>(info.nodeGraphToReplace, getNodeProperties().nodeID))
            held = old->held;
        if (!held) held = std::make_shared<composer::transpose::HeldNotes>();
        preparedOutput.reserve(4096);
    }

    void process(ProcessContext& pc) override
    {
        SCOPED_REALTIME_CHECK
        const auto source = input->getProcessedOutput();
        setAudioOutput(input.get(), source.audio);
        auto& out = pc.buffers.midi;
        if (!prepared) { out.swapWith(preparedOutput); prepared = true; }
        out.clear();
        out.isAllNotesOff = source.midi.isAllNotesOff;
        if (source.midi.isAllNotesOff) held->clear();
        // A publish landing between the loads skips one read; the second always settles.
        bool raced = false;
        const auto* snapshot = composer::transpose::acquire(*slot, &raced);
        if (raced) snapshot = composer::transpose::acquire(*slot, &raced);
        if (snapshot == nullptr && held->size() == 0)
        {
            composer::transpose::release(*slot);
            out.mergeFrom(source.midi);
            return;
        }
        const auto beats = getEditBeatRange();
        const auto seconds = getEditTimeRange().getLength().inSeconds();
        const auto from = beats.getStart().inBeats(), length = beats.getLength().inBeats();
        for (const auto& message : source.midi)
        {
            using composer::transpose::Kind;
            const auto kind = message.isNoteOn() ? Kind::noteOn : message.isNoteOff() ? Kind::noteOff
                            : message.isAftertouch() ? Kind::pressure : Kind::other;
            // SysEx and other long payloads are deep-copied by JUCE (an allocation); the D21 gate after this node drops
            // them anyway, so they stop here.
            if (message.getRawDataSize() > 3) continue;
            if (kind == Kind::other) { out.add(message); continue; }
            int offset = 0;
            if (snapshot != nullptr)
            {
                const auto fraction = seconds > 0 ? juce::jlimit(0.0, 1.0, message.getTimeStamp() / seconds) : 0.0;
                offset = composer::transpose::offsetAt(snapshot->events, from + fraction * length);
            }
            const auto result = composer::transpose::apply(*held, kind, static_cast<std::uint32_t>(message.mpeSourceID),
                                                           message.getChannel(), message.getNoteNumber(), offset);
            if (!result.send) continue;
            if (result.pitch == message.getNoteNumber()) { out.add(message); continue; }
            auto moved = message;
            moved.setNoteNumber(result.pitch);
            out.add(moved);
        }
        composer::transpose::release(*slot);
    }

private:
    juce::ReferenceCountedObjectPtr<AudioTrack> track;
    std::unique_ptr<Node> input;
    std::shared_ptr<composer::transpose::Slot> slot;
    std::shared_ptr<composer::transpose::HeldNotes> held;
    MidiMessageArray preparedOutput;
    bool prepared = false;
};
}
