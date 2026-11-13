#pragma once
#include "TrackRouting.h"

// D100: included by the build-local Tracktion playback TU, like TrackLatencyNode.h. On a MIDI track that
// holds audio parts, the audio of the track input bypasses the Plugin slot (an instrument or an instrument
// rack) and joins its output before the first insert. The slot gets the MIDI alone; a tap carries the audio
// alone; Tracktion's SummingNode delays the tap by the slot's latency, so both stay sample aligned.
// No allocation, lock or I/O on the audio thread: MIDI storage is reserved in prepareToPlay.
namespace tracktion::inline engine
{
// The Plugin slot of a MIDI track with audio parts, or nullptr when nothing has to bypass it. Message
// thread, graph construction only.
inline Plugin* composerAudioPartBypassSlot (PluginList& list)
{
    auto* track = dynamic_cast<AudioTrack*> (list.getOwnerTrack());
    if (track == nullptr || composer::trackRole::read (track->state) != composer::trackRole::Role::hybrid
        || composer::trackKind::read (track->state) != composer::trackKind::Kind::midi)
        return nullptr;
    bool audioParts = false;
    for (auto* clip : track->getClips())
        if (dynamic_cast<AudioClipBase*> (clip) != nullptr) { audioParts = true; break; }
    if (! audioParts) return nullptr;
    for (auto* plugin : list)
    {
        const bool instrumentFlag = static_cast<bool> (plugin->state["composerInstrument"]);
        if (auto* external = dynamic_cast<ExternalPlugin*> (plugin); external != nullptr && (instrumentFlag || external->isSynth()))
            return plugin;
        if (dynamic_cast<RackInstance*> (plugin) != nullptr && instrumentFlag)
            return plugin;
    }
    return nullptr;
}

// Feeds the Plugin slot: the input's MIDI, silent audio.
class ComposerSlotMidiOnlyNode final : public tracktion::graph::Node
{
public:
    explicit ComposerSlotMidiOnlyNode (std::unique_ptr<Node> source) : input (std::move (source)) {}
    tracktion::graph::NodeProperties getNodeProperties() override
    {
        auto props = input->getNodeProperties();
        hash_combine (props.nodeID, 0xD100A1u);
        return props;
    }
    std::vector<Node*> getDirectInputNodes() override { return { input.get() }; }
    bool isReadyToProcess() override { return input->hasProcessed(); }
    void prepareToPlay (const tracktion::graph::PlaybackInitialisationInfo&) override { preparedMidi.reserve (4096); }
    void process (ProcessContext& pc) override
    {
        // The audio output is cleared by the graph before process; only MIDI is forwarded.
        if (! prepared) { pc.buffers.midi.swapWith (preparedMidi); prepared = true; }
        pc.buffers.midi.copyFrom (input->getProcessedOutput().midi);
    }
private:
    std::unique_ptr<Node> input;
    MidiMessageArray preparedMidi;
    bool prepared = false;
};

// Reads the same input without owning it: its audio, no MIDI. The D38 telemetry does not count the
// LatencyNode that balances this tap as a PDC wait (TrackLatencyNode.h).
class ComposerAudioPartTapNode final : public tracktion::graph::Node
{
public:
    explicit ComposerAudioPartTapNode (Node& source) : input (&source) {}
    tracktion::graph::NodeProperties getNodeProperties() override
    {
        auto props = input->getNodeProperties();
        props.hasMidi = false;
        hash_combine (props.nodeID, 0xD100A2u);
        return props;
    }
    std::vector<Node*> getDirectInputNodes() override { return { input }; }
    bool isReadyToProcess() override { return input->hasProcessed(); }
    void process (ProcessContext& pc) override { copy (pc.buffers.audio, input->getProcessedOutput().audio); }
private:
    Node* input;
};
}
