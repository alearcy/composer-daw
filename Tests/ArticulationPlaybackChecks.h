#pragma once
#include "RackPerformanceChecks.h"
#include "RackPresetChecks.h"
#include <tracktion_engine/playback/graph/tracktion_PluginNode.h>

namespace composer
{
class ArticulationOpaqueEffect final : public PresetTestEffect
{
public:
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; }
};
inline void checkArticulationOpaquePath(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("D63Opaque"));
    te::Engine::getEngines()[0]->getPluginManager().createPluginInstance = [](const juce::PluginDescription& d, double, int, juce::String&) -> std::unique_ptr<juce::AudioPluginInstance>
    { return d.name == "D59.5 test effect" ? std::make_unique<ArticulationOpaqueEffect>() : nullptr; };
    auto& edit = RackMidiChecks::liveEdit();
    const auto track = session.trackIdentity(0);
    require(session.addInstrumentRack(track).wasOk(), "D63 opaque: rack");
    const auto rack = session.instrumentRack(track);
    require(session.addRackNode(rack, rackNode::articulationType, {}).wasOk()
        && session.addRackPlugin(rack, RackPresetChecks::testEffect(), {}).wasOk(), "D63 opaque: real external plugin");
    const auto view = *session.rack(rack);
    const auto split = *RackMidiChecks::node(view, rackNode::articulationType);
    const auto external = std::find_if(view.nodes.begin(), view.nodes.end(), [](const auto& n) { return n.plugin; });
    require(external != view.nodes.end(), "D63 opaque: hosted plugin identity");
    const auto part = session.selectedPart();
    require(session.setArticulationDirection(part, { {}, 0, rack, split.id, split.outputs[0].via }).wasOk(), "D63 opaque: retained direction");
    require(session.connectRack(rack, { ProjectSession::rackInput, 0, split.id, 0 }).wasOk()
        && session.connectRack(rack, { split.id, 0, external->id, 0 }).wasOk()
        && session.validateArticulationPlayback().wasOk(), "D63 opaque: external plugin after Split is supported");
    require(session.disconnectRack(rack, { { split.id, 0, external->id, 0 }, { ProjectSession::rackInput, 0, split.id, 0 } }).wasOk()
        && session.connectRack(rack, { ProjectSession::rackInput, 0, external->id, 0 }).wasOk()
        && session.validateArticulationPlayback().wasOk(), "D63 opaque: disconnected external branch is supported");
    require(session.connectRack(rack, { external->id, 0, split.id, 0 }).wasOk(), "D63 opaque: upstream cable");
    const auto saved = part.createCopy();
    require(session.validateArticulationPlayback().failed() && session.play().failed() && part.isEquivalentTo(saved)
        && !session.isPlaying(), "D63 opaque: refuse playback before device work, retain directions");
    require(session.setRackNodesBypassed(rack, { external->id }, true).wasOk() && session.validateArticulationPlayback().wasOk(),
        "D63 opaque: native bypass preserves typed context");
    require(session.setRackNodesBypassed(rack, { external->id }, false).wasOk(), "D63 opaque: enable opaque boundary");
    std::vector<juce::ValueTree> notes;
    require(session.addNotes({ { 0, 1, 60, 100 } }, notes).wasOk(), "D63 opaque: source attack");
    const auto file = directory.getChildFile("D63Opaque.wav");
    require(te::Renderer::renderToFile(edit, file, false) && session.takeArticulationPlaybackError().contains("external MIDI")
        && part.getChildWithName(directions::listType).isEquivalentTo(saved.getChildWithName(directions::listType)),
        "D63 opaque: graph blocks and reports before losing provenance");
    struct BoundaryInput final : tracktion::graph::Node
    {
        std::uint64_t target = 0;
        tracktion::graph::NodeProperties getNodeProperties() override
        { tracktion::graph::NodeProperties p; p.hasMidi = p.hasAudio = true; p.numberOfChannels = 2; p.nodeID = 0xd6300; return p; }
        std::vector<Node*> getDirectInputNodes() override { return {}; }
        bool isReadyToProcess() override { return true; }
        void process(ProcessContext& pc) override
        {
            for (int pitch = 60; pitch < 63; ++pitch)
            {
                te::MidiMessageWithSource m(juce::MidiMessage::noteOn(1, pitch, (juce::uint8) 100), 123);
                if (pitch != 60) m.composerAttack = { 1, target, 1, 0, 0, true, false, midi::AttackContext::Position::editBeats };
                if (pitch == 62) m.composerAttack.routedTarget = target;
                pc.buffers.midi.add(m);
            }
        }
    };
    {
        tracktion::graph::PlayHead playHead;
        tracktion::graph::PlayHeadState playState(playHead);
        te::ProcessState state(playState, edit.tempoSequence);
        auto input = std::make_unique<BoundaryInput>(); input->target = te::EditItemID::fromString(split.id).getRawID();
        auto* plugin = RackMidiChecks::plugin(rack, external->id);
        auto node = std::make_unique<te::PluginNode>(std::move(input), te::Plugin::Ptr(plugin), 48000, 512, nullptr, state, true, true, 2);
        tracktion::graph::SimpleNodePlayer player(std::move(node), 48000, 512);
        playHead.play({ 0, 48000 }, false); state.update(48000, { 0, 512 }, te::ProcessState::UpdateContinuityFlags::yes);
        choc::buffer::ChannelArrayBuffer<float> audio(2, 512);
        te::MidiMessageArray output;
        player.process({ 512, { 0, 512 }, { audio.getView(), output } });
        std::vector<int> pitches; for (const auto& m : output) if (m.isNoteOn()) pitches.push_back(m.getNoteNumber());
        require(pitches == std::vector<int> { 60, 62 } && session.takeArticulationPlaybackError().contains("external MIDI"),
            "D63 opaque: actual PluginNode guard keeps live and post-Split notes, blocks unresolved directed input");
    }
    RackPresetChecks::hostTestEffect(false);
}
inline void checkArticulationPlayback(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("D63Playback"));
    const auto track = session.trackIdentity(0);
    require(session.addInstrumentRack(track).wasOk(), "D63 playback: rack");
    const auto rack = session.instrumentRack(track);
    require(session.addRackNode(rack, rackNode::articulationType, {}).wasOk(), "D63 playback: Split");
    const auto node = *RackMidiChecks::node(*session.rack(rack), rackNode::articulationType);
    auto& split = dynamic_cast<rackNode::ArticulationSplitNode&>(*RackMidiChecks::plugin(rack, node.id));
    split.initialise({ {}, 48000, 512 });
    midi::DirectionSnapshot snapshot;
    snapshot.target = split.itemID.getRawID(); snapshot.epoch = 1;
    const auto partID = te::EditItemID::fromID(session.selectedPart()).getRawID();
    snapshot.parts.push_back({ partID, 0, 8, { { 0, 2, 0, 1, 0 }, { 2, 8, 1, 4, 1 } } });
    const auto event = [&](bool on, double attack, std::uint32_t source = 101)
    {
        te::MidiMessageWithSource message(on ? juce::MidiMessage::noteOn(1, 60, (juce::uint8)100) : juce::MidiMessage::noteOff(1, 60), source);
        message.composerAttack = { partID, snapshot.target, snapshot.epoch, attack, 0, true, false, midi::AttackContext::Position::editBeats };
        return message;
    };
    std::int64_t reference = 0;
    const auto block = [&](std::initializer_list<te::MidiMessageWithSource> messages, bool fresh = true, int size = 512, bool bypass = false)
    {
        auto& feed = *split.feed;
        if (fresh) { ++feed.serial; feed.blockStart = reference; feed.blockSamples = 512; reference += 512; }
        feed.sampleRate = 48000; feed.advanced = false; feed.reset = false; feed.directions = &snapshot;
        te::MidiMessageArray output; output.reserve(midi::eventCapacity);
        for (const auto& message : messages) output.addMidiMessage(message, 0.0, message.mpeSourceID);
        juce::AudioBuffer<float> audio(2, size);
        te::PluginRenderContext context(&audio, 0, size, &output, 0, {}, true, false, false, false);
        if (bypass) split.applyBypassedToBuffer(context); else split.applyToBuffer(context);
        return output;
    };
    const auto note = [](const te::MidiMessageArray& messages, bool on) -> const te::MidiMessageWithSource&
    {
        for (const auto& m : messages) if (m.getNoteNumber() == 60 && (on ? m.isNoteOn() : m.isNoteOff())) return m;
        throw std::runtime_error("D63 playback: expected routed note");
    };
    auto first = block({ event(true, 1) }, true, 128);
    require(first.size() == 3 && first[0].isNoteOn() && first[0].getNoteNumber() == 24
            && first[1].isNoteOff() && note(first, true).composerAttack.routedRow == 0,
            "D63 playback: Legato keyswitch precedes original attack");
    auto second = block({ event(true, 3) }, false, 128);
    require(note(second, true).composerAttack.routedRow == 1 && RackPerformanceChecks::noteOffs(second) == 1,
            "D63 playback: later sub-block changes row without releasing held Legato");
    te::MidiMessageArray combined; combined.reserve(midi::eventCapacity);
    combined.mergeFrom(first); combined.mergeFrom(second);
    for (size_t row = 0; row < node.outputs.size(); ++row)
    {
        auto* outlet = RackMidiChecks::plugin(rack, node.outputs[row].via);
        outlet->initialise({ {}, 48000, 512 });
        auto copy = combined;
        juce::AudioBuffer<float> audio(2, 512);
        te::PluginRenderContext context(&audio, 0, 512, &copy, 0, {}, true, false, false, false);
        outlet->applyToBuffer(context);
        int notes = 0;
        for (const auto& m : copy) if (m.isNoteOn() && m.getNoteNumber() == 60) ++notes;
        require(notes == 1, "D63 playback: real outlets route merged host sub-blocks by message ownership");
    }
    auto off = block({ event(false, 4, 202) }, false, 128);
    require(note(off, false).composerAttack.routedRow == 0 && note(off, false).mpeSourceID == 101
            && note(off, false).composerAttack.sourceTime == 1, "D63 playback: first same-pitch release keeps attack, row and original MPE source");
    off = block({ event(false, 5) }, false, 128);
    require(note(off, false).composerAttack.routedRow == 1, "D63 playback: second same-pitch release owns its later row");
    first = block({ event(true, 1) });
    off = block({ event(false, 4) }, true, 512, true);
    require(note(off, false).composerAttack.routedRow == 0, "D63 playback: bypass preserves held release ownership");
    first = block({ event(true, 3) }, true, 512, true);
    off = block({ event(false, 5) });
    require(note(first, true).composerAttack.routedRow == -1 && note(off, false).composerAttack.routedRow == -1,
            "D63 playback: a bypassed attack and its later release stay passthrough");
    snapshot.parts.front().spans.front().row = -1;
    require(block({ event(true, 1) }).isEmpty() && session.takeArticulationPlaybackError().isNotEmpty(),
            "D63 playback: unavailable row is reported without rebinding");
    block({ event(false, 4) });
    snapshot.parts.front().spans.front().row = 0;
    require(session.setRackNodeText(rack, node.id, "out1", "F0,CC1:23,PR0:0:1,CH2").wasOk(), "D63 playback: compound Sends");
    first = block({ event(true, 1) });
    require(first.size() == 7 && first[0].isNoteOn() && first[0].getNoteNumber() == 29 && first[0].getChannel() == 2
        && first[2].isController() && first[2].getControllerNumber() == 1 && first[2].getControllerValue() == 23
        && first[5].isProgramChange() && first[5].getProgramChangeNumber() == 0
        && note(first, true).getChannel() == 1 && note(first, true).composerAttack.routedRow == 0,
        "D63 playback: resumed original attack takes its complete old-row setup before the note");
    block({ event(false, 4) });
    for (const auto rate : { 44100.0, 48000.0, 96000.0 })
    {
        split.reset();
        const int size = rate == 44100 ? 32 : rate == 48000 ? 128 : 1024;
        auto& channel = *split.feed;
        ++channel.serial; channel.sampleRate = rate; channel.blockSamples = size;
        channel.advanced = false; channel.rebuilt = false; channel.reset = false;
        te::MidiMessageArray output; output.reserve(midi::eventCapacity);
        output.add(event(true, 1)); output.add(event(false, 5), (size - 1) / rate);
        juce::AudioBuffer<float> audio(2, size);
        te::PluginRenderContext context(&audio, 0, size, &output, 0, {}, true, false, false, false);
        split.applyToBuffer(context);
        require(note(output, true).composerAttack.routedRow == 0 && note(output, false).composerAttack.routedRow == 0,
                "D63 playback: attack ownership survives variable device rates and buffers");
    }
    split.reset(); reference = 0;
    require(session.setRackNodeValue(rack, node.id, "advance1", 50).wasOk(), "D63 playback: row advance");
    auto& feed = *split.feed;
    bool sawOwnedOff = false;
    for (int i = 0; i < 7; ++i)
    {
        ++feed.serial; feed.blockStart = i * 512; feed.blockSamples = 512; feed.sampleRate = 48000;
        feed.advanced = true; feed.reset = i == 0; feed.rebuilt = i == 1; feed.events.clear(); feed.directions = &snapshot;
        auto originalAttack = event(true, 1).composerAttack;
        if (i <= 1)
        {
            feed.events.push_back({ 1000, juce::MidiMessage::noteOn(1, 60, (juce::uint8)100), originalAttack });
            feed.events.push_back({ 5000, juce::MidiMessage::noteOff(1, 60), originalAttack });
        }
        te::MidiMessageArray output; output.reserve(midi::eventCapacity);
        juce::AudioBuffer<float> audio(2, 512);
        te::PluginRenderContext context(&audio, 0, 512, &output, 0, {}, true, false, false, false);
        split.applyToBuffer(context);
        if (i == 0) require(output.size() == 7 && output[2].isController() && output[2].getControllerNumber() == 1
            && output[5].isProgramChange() && output[0].getTimeStamp() == note(output, true).getTimeStamp(),
            "D63 playback: complete Sends share the advanced attack timestamp");
        for (const auto& m : output)
            if (m.getNoteNumber() == 60)
            {
                if (m.isNoteOn()) require(i == 0, "D63 playback: graph replacement cannot replay an already advanced attack");
                if (m.isNoteOff())
                {
                    require(i == 5 && m.composerAttack.routedRow == 0 && m.composerAttack.sourceTime == 1,
                            "D63 playback: rebuilt advance queue preserves original attack and release timing");
                    sawOwnedOff = true;
                }
            }
    }
    require(sawOwnedOff, "D63 playback: rebuilt advanced note is released");

    require(session.addRackNode(rack, rackNode::transposeType, {}).wasOk(), "D63 playback: native transform");
    const auto transposeID = RackMidiChecks::node(*session.rack(rack), rackNode::transposeType)->id;
    auto& transpose = *RackMidiChecks::plugin(rack, transposeID);
    transpose.initialise({ {}, 48000, 512 });
    const auto throughTranspose = [&](te::MidiMessageWithSource message)
    {
        te::MidiMessageArray output; output.reserve(midi::eventCapacity); output.add(message);
        juce::AudioBuffer<float> audio(2, 512);
        te::PluginRenderContext context(&audio, 0, 512, &output, 0, {}, true, false, false, false);
        transpose.applyToBuffer(context); return output;
    };
    require(session.setRackNodeValue(rack, transposeID, "semitones", 2).wasOk()
            && throughTranspose(event(true, 1))[0].getNoteNumber() == 62, "D63 playback: first transformed attack");
    auto otherOn = event(true, 3, 303); otherOn.composerAttack.part += 1;
    require(session.setRackNodeValue(rack, transposeID, "semitones", 3).wasOk()
            && throughTranspose(otherOn)[0].getNoteNumber() == 63, "D63 playback: later same-key attack uses changed transform");
    auto otherOff = event(false, 5, 404); otherOff.composerAttack.part += 1;
    off = throughTranspose(event(false, 4, 202));
    require(off.size() == 1 && off[0].getNoteNumber() == 62 && off[0].mpeSourceID == 101
            && throughTranspose(otherOff)[0].getNoteNumber() == 63,
            "D63 playback: native transform releases each source on its owned destination");
    throughTranspose(event(true, 1));
    te::MidiMessageArray stopped; stopped.reserve(midi::eventCapacity);
    juce::AudioBuffer<float> stopAudio(2, 512);
    te::PluginRenderContext stopContext(&stopAudio, 0, 512, &stopped, 0, {}, false, false, false, false);
    transpose.applyToBuffer(stopContext);
    require(stopped.size() == 1 && stopped[0].isNoteOff() && stopped[0].getNoteNumber() == 63,
            "D63 playback: stopping releases transformed clip ownership without a source note-off");
    throughTranspose(event(true, 1));
    te::MidiMessageArray located; located.reserve(midi::eventCapacity); located.add(otherOn);
    te::PluginRenderContext locateContext(&stopAudio, 0, 512, &located, 0,
        te::TimeRange(te::TimePosition::fromSeconds(1), te::TimePosition::fromSeconds(1 + 512.0 / 48000)), true, false, false, false);
    transpose.applyToBuffer(locateContext);
    require(located.size() == 2 && RackPerformanceChecks::noteOffs(located) == 1
        && !dynamic_cast<rackNode::MidiNode&>(transpose).routingOverflow.load(), "D63 playback: a seek releases old ownership and accepts the reconstructed attack in one block");
    transpose.reset();
    te::MidiMessageArray saturated; saturated.reserve(midi::eventCapacity);
    for (int i = 0; i < 512; ++i) { auto m = event(true, 1); m.composerAttack.part += i; saturated.add(m); }
    te::PluginRenderContext saturatedContext(&stopAudio, 0, 512, &saturated, 0, {}, true, false, false, false);
    transpose.applyToBuffer(saturatedContext);
    saturated.clear();
    for (int i = 0; i < midi::eventCapacity; ++i) saturated.addMidiMessage(juce::MidiMessage::controllerEvent(1, 1, 0), 0);
    te::PluginRenderContext pendingContext(&stopAudio, 0, 512, &saturated, 0, locateContext.editTime, true, false, false, false);
    transpose.applyToBuffer(pendingContext);
    const auto recovered = throughTranspose(event(true, 1));
    require(RackPerformanceChecks::noteOffs(recovered) == 512
        && std::none_of(recovered.begin(), recovered.end(), [](const auto& m) { return m.isNoteOn(); })
        && session.takeArticulationPlaybackError().contains("capacity"), "D63 playback: deferred cleanup stays bounded and blocks new ownership until releases fit");
    transpose.reset();

    require(session.addRackNode(rack, rackNode::arpeggiatorType, {}).wasOk(), "D63 playback: generator stop fixture");
    auto& arp = *RackMidiChecks::plugin(rack, RackMidiChecks::node(*session.rack(rack), rackNode::arpeggiatorType)->id);
    arp.initialise({ {}, 48000, 512 });
    te::MidiMessageArray generated; generated.reserve(midi::eventCapacity); generated.add(event(true, 1));
    te::PluginRenderContext running(&stopAudio, 0, 512, &generated, 0, {}, true, false, false, false);
    arp.applyToBuffer(running);
    require(std::any_of(generated.begin(), generated.end(), [](const auto& m) { return m.isNoteOn(); }), "D63 playback: generated owned attack");
    stopped.clear(); arp.applyToBuffer(stopContext);
    require(RackPerformanceChecks::noteOffs(stopped) >= 1
            && std::none_of(stopped.begin(), stopped.end(), [](const auto& m) { return m.isNoteOn(); }),
            "D63 playback: stopping clears directed generator voices and pending notes");

    split.reset(); feed.advanced = false; feed.rebuilt = false;
    first = block({ event(true, 1) });
    te::MidiMessageArray flood; flood.reserve(midi::eventCapacity);
    for (size_t i = 0; i < midi::Routes::capacity; ++i) flood.add(event(true, 1));
    ++feed.serial; feed.blockStart += 512; feed.blockSamples = 512;
    juce::AudioBuffer<float> floodAudio(2, 512);
    te::PluginRenderContext floodContext(&floodAudio, 0, 512, &flood, 0, {}, true, false, false, false);
    split.applyToBuffer(floodContext);
    require(std::none_of(flood.begin(), flood.end(), [](const auto& m) { return m.isNoteOn(); }) && RackPerformanceChecks::noteOffs(flood) >= 1
            && session.takeArticulationPlaybackError().contains("capacity"), "D63 playback: overflow aborts new attacks, releases owned notes and reports outside callback");
}

inline void checkArticulationRender(const juce::File& directory)
{
    for (const bool generated : { false, true })
    {
        ProjectSession session(directory.getChildFile(generated ? "D63GeneratedRender" : "D63DirectRender"));
        auto& edit = RackMidiChecks::liveEdit();
        const auto track = session.trackIdentity(0);
        require(session.addInstrumentRack(track).wasOk(), "D63 render: rack");
        const auto rack = session.instrumentRack(track);
        require(session.addRackNode(rack, rackNode::articulationType, {}).wasOk(), "D63 render: Split");
        const auto split = *RackMidiChecks::node(*session.rack(rack), rackNode::articulationType);
        auto* type = RackMidiChecks::typeOf(rack);
        auto synth = edit.getPluginCache().createNewPlugin(te::FourOscPlugin::xmlTypeName, {});
        require(synth && type->addPlugin(synth, {}, false), "D63 render: native synth");
        require(session.disconnectRack(rack, { { ProjectSession::rackInput, 0, ProjectSession::rackOutput, 0 },
            { ProjectSession::rackInput, 1, ProjectSession::rackOutput, 1 } }).wasOk(), "D63 render: remove passthrough");
        juce::String upstream = ProjectSession::rackInput;
        if (generated)
        {
            require(session.addRackNode(rack, rackNode::arpeggiatorType, {}).wasOk(), "D63 render: upstream generator");
            const auto arp = RackMidiChecks::node(*session.rack(rack), rackNode::arpeggiatorType)->id;
            require(session.connectRack(rack, { upstream, 0, arp, 0 }).wasOk(), "D63 render: real upstream path");
            upstream = arp;
        }
        require(session.connectRack(rack, { upstream, 0, split.id, 0 }).wasOk()
                && session.connectRack(rack, { split.id, 0, synth->itemID.toString(), 0 }).wasOk()
                && session.connectRack(rack, { synth->itemID.toString(), 0, ProjectSession::rackOutput, 1 }).wasOk(), "D63 render: only Legato reaches synth");
        const auto part = session.selectedPart();
        require(session.resizePart(part, 6).wasOk() && session.setRackNodeValue(rack, split.id, "articulation", 1).wasOk()
                && session.setArticulationDirection(part, { {}, 0, rack, split.id, split.outputs[0].via }).wasOk()
                && session.setArticulationDirection(part, { {}, 3, rack, split.id, split.outputs[1].via }).wasOk(), "D63 render: directions override current selector");
        std::vector<juce::ValueTree> notes;
        require(session.addNotes(generated ? std::vector<NoteValue> { { 0.5, 5, 60, 100 } }
            : std::vector<NoteValue> { { 0.5, 0.5, 60, 100 }, { 4, 0.5, 64, 100 } }, notes).wasOk(), "D63 render: source music");
        const auto file = directory.getChildFile(generated ? "D63Generated.wav" : "D63Direct.wav");
        require(te::Renderer::renderToFile(edit, file, false), "D63 render: actual track/rack render");
        juce::AudioFormatManager formats; formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
        require(reader != nullptr, "D63 render: output reader");
        juce::AudioBuffer<float> audio(2, static_cast<int>(reader->lengthInSamples));
        reader->read(&audio, 0, audio.getNumSamples(), 0, true, true);
        const auto rate = reader->sampleRate;
        require(audio.getNumSamples() > rate * 2.25
                && audio.getMagnitude(0, static_cast<int>(rate * 0.3), static_cast<int>(rate * 0.15)) > 0.01f
                && audio.getMagnitude(0, static_cast<int>(rate * 2.05), static_cast<int>(rate * 0.15)) < 1.0e-4f,
                "D63 render: Legato is audible and later Staccato attacks use the unconnected outlet");
        require(session.takeArticulationPlaybackError().isEmpty(), "D63 render: no hidden capacity or binding fault");
        if (!generated)
        {
            auto edits = session.notes();
            edits[0].value.duration = 4; edits[1].value.duration = 2;
            require(session.editNotes(edits).wasOk(), "D63 chase: sustained Legato crosses Staccato change");
            const auto chasedFile = directory.getChildFile("D63Chased.wav");
            require(te::Renderer::renderToFile("D63 original-attack chase", chasedFile, edit,
                te::TimeRange(te::TimePosition::fromSeconds(1.75), te::TimePosition::fromSeconds(3.25)), te::toBitSet(te::getAllTracks(edit)), true, false, {}, false),
                "D63 chase: actual graph starts after the direction change");
            std::unique_ptr<juce::AudioFormatReader> chasedReader(formats.createReaderFor(chasedFile));
            require(chasedReader != nullptr, "D63 chase: rendered file");
            juce::AudioBuffer<float> chasedAudio(2, (int) chasedReader->lengthInSamples);
            chasedReader->read(&chasedAudio, 0, chasedAudio.getNumSamples(), 0, true, true);
            const auto chaseRate = chasedReader->sampleRate;
            require(chasedAudio.getMagnitude(0, (int) (chaseRate * 0.05), (int) (chaseRate * 0.1)) > 0.01f
                && chasedAudio.getMagnitude(0, (int) (chaseRate * 1.1), (int) (chaseRate * 0.1)) < 1.0e-4f,
                "D63 chase: original Legato resumes; later Staccato remains on its own outlet");
        }
    }
}
}
