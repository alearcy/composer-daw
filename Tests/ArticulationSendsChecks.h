#pragma once
#include "RackPerformanceChecks.h"
#include <thread>
#include <tracktion_engine/testing/tracktion_EnginePlayer.h>

namespace composer
{
class SendsReceiver final : public PresetTestEffect
{
public:
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
    {
        for (const auto metadata : midi)
        {
            const auto message = metadata.getMessage();
            if (count < messages.size()) messages[count++] = message;
        }
        audio.clear(); midi.clear();
    }
    std::array<juce::MidiMessage, 1024> messages;
    size_t count = 0;
};

inline void checkImmediateLiveSends(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("D63ImmediateLive"));
    const auto track = session.trackIdentity(0);
    require(session.addInstrumentRack(track).wasOk(), "D63 live Sends: rack");
    const auto rack = session.instrumentRack(track);
    require(session.addRackNode(rack, rackNode::articulationType, {}).wasOk(), "D63 live Sends: Split");
    const auto model = *session.rack(rack);
    const auto node = *RackMidiChecks::node(model, rackNode::articulationType);
    auto& split = dynamic_cast<rackNode::ArticulationSplitNode&>(*RackMidiChecks::plugin(rack, node.id));
    require(session.setRackNodeText(rack, node.id, "trigger2", "F0").wasOk()
        && session.setRackNodeText(rack, node.id, "out2", "CC58:13,CH2").wasOk()
        && session.setRackNodeValue(rack, node.id, "advance2", 250).wasOk(), "D63 live Sends: physical F0 selects CC58 Spiccato");
    for (auto* plugin : RackMidiChecks::typeOf(rack)->getPlugins()) plugin->initialise({ {}, 48000, 64 });
    const auto block = [&](std::initializer_list<te::MidiMessageWithSource> input, bool bypass = false)
    {
        te::MidiMessageArray midi; midi.reserve(midi::eventCapacity);
        for (const auto& m : input) midi.add(m, 11.0 / 48000);
        juce::AudioBuffer<float> audio(2, 64);
        te::PluginRenderContext context(&audio, 0, 64, &midi, 0, {}, false, false, false, false);
        if (bypass) split.applyBypassedToBuffer(context); else split.applyToBuffer(context);
        return midi;
    };
    const auto on = [](int pitch) { return te::MidiMessageWithSource(RackPerformanceChecks::on(1, pitch, 80), 101); };
    const auto off = [](int pitch) { return te::MidiMessageWithSource(RackPerformanceChecks::off(1, pitch), 101); };
    auto output = block({ on(29) });
    require(output.size() == 1 && output[0].isController() && output[0].getControllerNumber() == 58
        && output[0].getControllerValue() == 13 && output[0].getChannel() == 2
        && output[0].getTimeStamp() == 11.0 / 48000 && output[0].composerAttack.routedRow == 1
        && split.playingRow() == 1, "D63 live Sends: keyswitch alone sends immediately at stopped transport, correct channel/time/outlet");
    require(block({ off(29) }).isEmpty(), "D63 live Sends: physical trigger release is consumed");
    output = block({ on(29) });
    require(output.size() == 1 && output[0].isController(), "D63 live Sends: pressing the same keyswitch reasserts its setup");
    require(block({ off(29) }).isEmpty(), "D63 live Sends: repeated trigger release is consumed");
    output = block({ on(60) });
    require(output.size() == 1 && output[0].isNoteOn() && output[0].getNoteNumber() == 60 && output[0].getChannel() == 1,
        "D63 live Sends: next musical note uses selected row without duplicate setup or channel rewrite");
    output = block({ on(24) });
    require(output.size() == 2 && output[0].isNoteOn() && output[0].getNoteNumber() == 24 && output[0].getVelocity() == 100 && output[1].isNoteOff()
        && output[0].composerAttack.routedRow == 0, "D63 live Sends: default note Sends are immediate, with matching release");
    output = block({ off(60) });
    require(output.size() == 1 && output[0].isNoteOff() && output[0].composerAttack.routedRow == 1,
        "D63 live Sends: held musical note releases on its original row after a live switch");
    block({ off(24) });
    require(session.setRackNodeText(rack, node.id, "trigger2", "CC32:3").wasOk()
        && session.setRackNodeText(rack, node.id, "out2", "F0,CC58:13,PR0:0:1").wasOk(), "D63 live Sends: compound setup on CC trigger");
    output = block({ { juce::MidiMessage::controllerEvent(3, 32, 3), 101 } });
    require(output.size() == 6 && output[0].isNoteOn() && output[0].getNoteNumber() == 29 && output[0].getChannel() == 3
        && output[2].isController() && output[2].getControllerNumber() == 58 && output[5].isProgramChange(),
        "D63 live Sends: CC selection shares complete ordered emission with inherited channel");
    require(session.setRackNodeText(rack, node.id, "trigger2", "PC 5").wasOk(), "D63 live Sends: program trigger");
    require(block({ { juce::MidiMessage::programChange(1, 4), 101 } }).size() == 6, "D63 live Sends: program selection is immediate");
    require(session.setRackNodeText(rack, node.id, "trigger2", "F0").wasOk(), "D63 live Sends: note trigger restored");
    auto clipTrigger = on(29); clipTrigger.composerAttack.part = 99;
    require(block({ clipTrigger }).isEmpty(), "D63 live Sends: legacy clip selection retains note-attack timing");
    block({ off(29) });
    clipTrigger = on(29); clipTrigger.mpeSourceID = 222; split.feed->noteSource(222);
    require(block({ clipTrigger }).isEmpty(), "D63 live Sends: known clip-source fallback is not mistaken for physical input");
    output = block({ on(29) }, true);
    require(output.size() == 1 && output[0].isNoteOn() && output[0].getNoteNumber() == 29
        && output[0].composerAttack.routedRow == -1, "D63 live Sends: bypass passes raw physical key without generated setup");
    split.reset();
    require(session.setRackNodeText(rack, node.id, "out2", "").wasOk() && block({ on(29) }).isEmpty(),
        "D63 live Sends: explicit empty Sends emits no marker or raw trigger");
    juce::StringArray maximum;
    for (int i = 0; i < 16; ++i) maximum.add("PR0:0:1");
    require(session.setRackNodeText(rack, node.id, "out2", maximum.joinIntoString(",")).wasOk(), "D63 live Sends: bounded setup fixture");
    te::MidiMessageArray full; full.reserve(midi::eventCapacity);
    for (int i = 0; i < 100; ++i) full.add(on(29));
    juce::AudioBuffer<float> audio(2, 64);
    te::PluginRenderContext context(&audio, 0, 64, &full, 0, {}, false, false, false, false);
    split.applyToBuffer(context);
    require(full.isEmpty() && split.directionOverflow.exchange(false), "D63 live Sends: repeated physical selections cannot emit a partial sequence on overflow");
    split.reset();
    require(session.setRackNodeText(rack, node.id, "out2", "F0,G0,V50,CH2").wasOk(), "D63 velocity: live setup");
    block({ { juce::MidiMessage::controllerEvent(2, 1, 15), 101 } });
    output = block({ on(29) });
    require(output.size() == 4 && output[0].isNoteOn() && output[0].getVelocity() == 50
        && output[1].isNoteOff() && output[2].isNoteOn() && output[2].getVelocity() == 50
        && output[3].isNoteOff() && output[0].getChannel() == 2 && output[2].getChannel() == 2,
        "D63 velocity: same configured velocity for every live keyswitch, no automatic CC1");
    block({ off(29) });
    output = block({ on(67) });
    require(output.size() == 1 && output[0].isNoteOn() && output[0].getVelocity() == 80
        && output[0].getChannel() == 1, "D63 velocity: played musical note remains unchanged");
    output = block({ off(67) });
    require(output.size() == 1 && output[0].isNoteOff(), "D63 velocity: musical release preserved");
    require(session.setRackNodeText(rack, node.id, "out2", "F0,V50,CC1:10").wasOk(), "D63 velocity: explicit CC1");
    output = block({ on(29) });
    require(output.size() == 3 && output[2].isController() && output[2].getControllerValue() == 10,
        "D63 velocity: only explicitly configured CC1 follows the keyswitch");

}

inline void checkHostedSendsEdits(const juce::File& directory)
{
    MainComponent main(directory.getChildFile("D63HostedSends"));
    main.setSize(1024, 640);
    auto& session = RackEditorChecks::compoundSession(main);
    auto& edit = RackMidiChecks::liveEdit();
    te::Engine::getEngines()[0]->getPluginManager().createPluginInstance = [](const juce::PluginDescription& d, double, int, juce::String&) -> std::unique_ptr<juce::AudioPluginInstance>
    { return d.name == "D59.5 test effect" ? std::make_unique<SendsReceiver>() : nullptr; };
    const auto track = session.trackIdentity(0);
    require(RackEditorChecks::newCompoundRack(main), "D63 hosted Sends: rack");
    const auto rack = session.instrumentRack(track);
    require(session.addRackNode(rack, rackNode::articulationType, {}).wasOk()
        && session.addRackPlugin(rack, RackPresetChecks::testEffect(), {}).wasOk(), "D63 hosted Sends: real external plugin");
    const auto model = *session.rack(rack);
    const auto split = *RackMidiChecks::node(model, rackNode::articulationType);
    const auto host = std::find_if(model.nodes.begin(), model.nodes.end(), [](const auto& n) { return n.plugin; })->id;
    require(session.connectRack(rack, { ProjectSession::rackInput, 0, split.id, 0 }).wasOk()
        && session.connectRack(rack, { split.id, 0, host, 0 }).wasOk()
        && session.connectRack(rack, { split.id, 1, host, 0 }).wasOk()
        && session.connectRack(rack, { host, 0, ProjectSession::rackOutput, 1 }).wasOk(), "D63 hosted Sends: complete MIDI/audio path");
    auto* external = dynamic_cast<te::ExternalPlugin*>(RackMidiChecks::plugin(rack, host));
    auto* receiver = dynamic_cast<SendsReceiver*>(external->getAudioPluginInstance());
    require(receiver != nullptr, "D63 hosted Sends: hosted receiver");
    {
        require(session.setRackNodeText(rack, split.id, "trigger2", "F0").wasOk()
            && session.setRackNodeText(rack, split.id, "out2", "CC58:13").wasOk(), "D63 live host: mapped physical keyswitch");
        struct LiveSelection final : tracktion::graph::Node
        {
            tracktion::graph::NodeProperties getNodeProperties() override
            { tracktion::graph::NodeProperties p; p.hasMidi = p.hasAudio = true; p.numberOfChannels = 2; p.nodeID = 0xd63f0; return p; }
            std::vector<Node*> getDirectInputNodes() override { return {}; }
            bool isReadyToProcess() override { return true; }
            void process(ProcessContext& pc) override
            { pc.buffers.midi.add({ RackPerformanceChecks::on(1, 29, 80), 101 }, 5.0 / 48000); }
        };
        tracktion::graph::PlayHead playHead;
        tracktion::graph::PlayHeadState playState(playHead);
        te::ProcessState state(playState, edit.tempoSequence);
        std::unique_ptr<tracktion::graph::Node> path = std::make_unique<LiveSelection>();
        for (auto* plugin : { RackMidiChecks::plugin(rack, split.id), RackMidiChecks::plugin(rack, split.outputs[1].via), static_cast<te::Plugin*>(external) })
            path = std::make_unique<te::PluginNode>(std::move(path), te::Plugin::Ptr(plugin), 48000, 64, nullptr, state, true, true, 2);
        tracktion::graph::SimpleNodePlayer player(std::move(path), 48000, 64);
        state.update(48000, { 0, 64 }, te::ProcessState::UpdateContinuityFlags::yes);
        choc::buffer::ChannelArrayBuffer<float> audio(2, 64);
        te::MidiMessageArray output;
        receiver->count = 0;
        player.process({ 64, { 0, 64 }, { audio.getView(), output } });
        int selections = 0, attacks = 0;
        for (size_t i = 0; i < receiver->count; ++i)
        {
            const auto& m = receiver->messages[i];
            if (m.isController() && m.getControllerNumber() == 58 && m.getControllerValue() == 13) ++selections;
            if (m.isNoteOn()) ++attacks;
        }
        require(!playHead.isPlaying() && selections == 1 && attacks == 0,
            "D63 live host: physical keyswitch alone reaches hosted instrument through real PluginNode/Split/outlet while stopped");
    }
    const auto part = session.selectedPart();
    require(session.resizePart(part, 8).wasOk()
        && session.setArticulationDirection(part, { {}, 0, rack, split.id, split.outputs[0].via }).wasOk()
        && session.setArticulationDirection(part, { {}, 2, rack, split.id, split.outputs[1].via }).wasOk()
        && session.setArticulationDirection(part, { {}, 4, rack, split.id, split.outputs[0].via }).wasOk()
        && session.setArticulationDirection(part, { {}, 6, rack, split.id, split.outputs[1].via }).wasOk(), "D63 hosted Sends: repeated part-owned changes");
    std::vector<juce::ValueTree> notes;
    require(session.addNotes({ { 0.5, 1.5, 60, 100 }, { 2, 2, 62, 100 }, { 4, 2, 64, 100 }, { 6, 1, 65, 100 } }, notes).wasOk(), "D63 hosted Sends: release and next attack coincide across merged outlets");
    {
        require(session.setRackNodeText(rack, split.id, "out2", "F0").wasOk(), "D63 live edit: note Sends fixture");
        const auto changes = session.articulationDirections(part);
        const auto removed = std::find_if(changes.begin(), changes.end(), [](const auto& d) { return d.beat == 2; });
        require(removed != changes.end(), "D63 live edit: direction to delete");
        auto player = te::test_utilities::createEnginePlayer(edit,
            { .sampleRate = 48000, .blockSize = 256, .useMidiDevices = false, .inputChannels = 0, .outputChannels = 2 });
        auto* context = edit.getCurrentPlaybackContext();
        require(context != nullptr, "D63 live edit: allocated playback context");
        auto builds = std::make_shared<int>(0);
        context->setInsertOptionalLastStageNodeForDeviceCallback([builds](auto&, const auto&, auto path)
        { ++*builds; return path; });
        edit.restartPlayback(); edit.dispatchPendingUpdatesSynchronously();
        receiver->count = 0;
        player->process(24000);
        const auto before = *builds;
        require(session.deleteArticulationDirections(part, { removed->id }).wasOk(), "D63 live edit: delete future Staccato");
        edit.dispatchPendingUpdatesSynchronously();
        require(*builds > before, "D63 live edit: deleting a direction rebuilds the already allocated graph");
        player->process(48000);
        int articulation = -1; bool heard = false;
        for (size_t i = 0; i < receiver->count; ++i)
        {
            const auto& message = receiver->messages[i];
            if (message.isNoteOn() && (message.getNoteNumber() == 24 || message.getNoteNumber() == 29)) articulation = message.getNoteNumber();
            if (message.isNoteOn() && message.getNoteNumber() == 62)
            { heard = true; require(articulation == 24, "D63 live edit: deleted Staccato never reaches hosted instrument at next attack"); }
        }
        require(heard, "D63 live edit: future musical attack reached hosted receiver");
        // Raw Tracktion history avoids ProjectSession's explicit playback restart masking a missing listener.
        const auto afterDelete = *builds;
        require(edit.getUndoManager().undo(), "D63 live edit: raw undo");
        edit.dispatchPendingUpdatesSynchronously();
        require(*builds > afterDelete && session.articulationDirections(part).size() == 4,
            "D63 live edit: undo republishes restored directions without a session restart");
        const auto afterUndo = *builds;
        require(edit.getUndoManager().redo(), "D63 live edit: raw redo");
        edit.dispatchPendingUpdatesSynchronously();
        require(*builds > afterUndo && session.articulationDirections(part).size() == 3,
            "D63 live edit: redo republishes deleted directions");
        require(edit.getUndoManager().undo(), "D63 live edit: restore fixture");
        edit.dispatchPendingUpdatesSynchronously();
        context->setInsertOptionalLastStageNodeForDeviceCallback({});
        session.stop(); edit.getTransport().setPosition(te::TimePosition());
    }
    for (const auto* setting : { "F0", "F0,CC1:10", "F0" })
    {
        RackEditorChecks::commitSends(main, 2, setting);
        require(session.rackNodeText(rack, split.id, "out2") == setting, "D63 hosted Sends: native editor committed complete value");
        receiver->count = 0;
        require(te::Renderer::renderToFile(edit, directory.getChildFile("HostedSends.wav"), false), "D63 hosted Sends: render after edit");
        int switches = 0, controllers = 0, attacks = 0;
        for (size_t i = 0; i < receiver->count; ++i)
        {
            const auto& m = receiver->messages[i];
            if (m.isNoteOn() && m.getNoteNumber() == 29) ++switches;
            if (m.isController() && m.getControllerNumber() == 1 && m.getControllerValue() == 10) ++controllers;
            if (m.isNoteOn() && m.getNoteNumber() >= 60) ++attacks;
        }
        require(switches == 2 && attacks == 4 && (juce::String(setting).containsChar(',') ? controllers >= 1 : controllers == 0),
            "D63 hosted Sends: F0, compound F0/CC1, then restored F0 all reach the instrument");
    }
    {
        require(session.setControllerPoints(part, 1, { { 0, 127 }, { 2, 15 }, { 7.9, 127 } }, "CC1 articulation diagnostic").wasOk()
            && session.setRackNodeValue(rack, split.id, "advance1", 150).wasOk()
            && session.setRackNodeValue(rack, split.id, "skipFirst1", 1).wasOk(), "D63 CC1: sparse controller lane with mixed advances");
        RackEditorChecks::commitSends(main, 2, "F0,V50");
        receiver->count = 0;
        require(te::Renderer::renderToFile(edit, directory.getChildFile("HostedControllerLane.wav"), false), "D63 CC1: real hosted graph render");
        bool low = false, high = false, switched = false;
        int afterSwitch = -1;
        for (size_t i = 0; i < receiver->count; ++i)
        {
            const auto& m = receiver->messages[i];
            if (m.isNoteOn() && m.getNoteNumber() == 29)
            { require(m.getVelocity() == 50, "D63 velocity: clip keyswitch uses configured value"); switched = true; afterSwitch = -1; }
            if (m.isController() && m.getControllerNumber() == 1)
            {
                low |= m.getControllerValue() == 15; high |= m.getControllerValue() == 127;
                if (switched) afterSwitch = m.getControllerValue();
            }
            if (m.isNoteOn() && m.getNoteNumber() == 62)
                require(afterSwitch == -1 && m.getVelocity() == 100, "D63 velocity: clip musical velocity preserved without CC1 restoration");
        }
        require(low && high, "D63 CC1: authored lane values reach the hosted receiver through both outlets");
        require(session.setControllerPoints(part, 1, {}, "Clear CC1 diagnostic").wasOk()
            && session.setRackNodeValue(rack, split.id, "advance1", 0).wasOk(), "D63 CC1: restore fixture");
    }
    require(session.removeArticulationRow(rack, split.id, 1).wasOk()
        && session.setRackNodeValue(rack, split.id, "rows", 2).wasOk()
        && session.setRackNodeText(rack, split.id, "trigger2", "F0").wasOk(), "D63 hosted Sends: removed and recreated Staccato");
    const auto recreated = *RackMidiChecks::node(*session.rack(rack), rackNode::articulationType);
    require(session.connectRack(rack, { split.id, 1, host, 0 }).wasOk(), "D63 hosted Sends: recreated row is wired to the instrument");
    receiver->count = 0;
    require(te::Renderer::renderToFile(edit, directory.getChildFile("MissingSends.wav"), false)
        && session.takeArticulationPlaybackError().contains("unavailable"), "D63 hosted Sends: retained missing direction is reported");
    int missingAttacks = 0;
    for (size_t i = 0; i < receiver->count; ++i) if (receiver->messages[i].isNoteOn() && receiver->messages[i].getNoteNumber() >= 60) ++missingAttacks;
    require(missingAttacks == 2, "D63 hosted Sends: changing Sends cannot retarget notes owned by a deleted row");
    auto changes = session.articulationDirections(part);
    std::vector<directions::Direction> repaired;
    for (auto d : changes) if (!d.available)
    { d.row = recreated.outputs[1].via; d.rowToken.clear(); repaired.push_back(d); }
    require(repaired.size() == 2 && session.editArticulationDirections(part, repaired).wasOk(), "D63 hosted Sends: explicit direction repair");
    for (const auto* setting : { "F0,CC1:10", "F0" })
    {
        RackEditorChecks::commitSends(main, 2, setting);
        receiver->count = 0;
        require(te::Renderer::renderToFile(edit, directory.getChildFile("RepairedSends.wav"), false), "D63 hosted Sends: repaired graph render");
        int attacks = 0, switches = 0;
        for (size_t i = 0; i < receiver->count; ++i)
        {
            const auto& m = receiver->messages[i];
            if (m.isNoteOn() && m.getNoteNumber() >= 60) ++attacks;
            if (m.isNoteOn() && m.getNoteNumber() == 29) ++switches;
        }
        require(attacks == 4 && switches == 2 && session.takeArticulationPlaybackError().isEmpty(),
            "D63 hosted Sends: explicit repair restores repeated Staccato in compound and note-only form");
    }
    RackPresetChecks::hostTestEffect(false);
}

inline void checkArticulationSends(const juce::File& directory)
{
    using E = rackNode::ArticulationSends::Entry;
    const auto parsed = rackNode::parseSends(" f0, cc1 : 23, ch 2, PR0:127:128, v 50 ");
    require(parsed && parsed->count == 3 && parsed->channel == 2 && parsed->velocity == 50 && parsed->events() == 6
        && parsed->entries[2].c == 127 && parsed->text() == "F0,CC1:23,PR0:127:128,CH2,V50", "D63 Sends: canonical text and PR numbering");
    for (const auto* text : { "", "C-2", "G8", "127", "CC0:0", "CC127:127", "CC32 3", "CC32=3", "PC 1", "pc 128", "PR0:0:1", "F0,CH16", "F0,V1", "V127,F0", "F0,V100", "F0,CH16,V50" })
    {
        const auto value = rackNode::parseSends(text);
        require(value && rackNode::parseSends(value->text()) == value, "D63 Sends: valid boundary and canonical round trip");
    }
    for (const auto* text : { "V110", "F0,V0", "F0,V128", "F0,V50,V50", "F0,V100,V50", "F0,V-1", "F0,V1.5", "F0,V", "F0,V<40", ",F0", "F0,", "F0,,CC1:2", "CH1", "F0,CH1,CH1", "F0,CH0", "F0,CH17",
        "CC128:0", "CC1:128", "CC1:", "CC:1", "CC1::2", "PR0:1", "PR0:0:0", "PR0:0:129", "PR128:0:1", "PR0:128:1",
        "PR-1:0:1", "PR0:0:1:2", "PC 0", "PC 129", "C--2", "C2-", "G9", "128", "999999999999999999999", "CC99999999999999:1", "F0,nonsense" })
        require(!rackNode::parseSends(text), "D63 Sends: malformed and unsupported input rejected");
    juce::StringArray maximum;
    for (int i = 0; i < 16; ++i) maximum.add("PR127:127:128");
    require(rackNode::parseSends(maximum.joinIntoString(",") + ",CH16,V50")->events() == 48
        && !rackNode::parseSends(maximum.joinIntoString(",") + ",F0"), "D63 Sends: bounded expansion");

    ProjectSession session(directory.getChildFile("D63Sends"));
    const auto track = session.trackIdentity(0);
    require(session.addInstrumentRack(track).wasOk(), "D63 Sends: rack");
    const auto rack = session.instrumentRack(track);
    require(session.addRackNode(rack, rackNode::articulationType, {}).wasOk(), "D63 Sends: Split");
    const auto node = *RackMidiChecks::node(*session.rack(rack), rackNode::articulationType);
    auto& split = dynamic_cast<rackNode::ArticulationSplitNode&>(*RackMidiChecks::plugin(rack, node.id));
    auto& history = RackMidiChecks::liveEdit().getUndoManager();
    const auto set = [&](int row, const juce::String& text) { return session.setRackNodeText(rack, node.id, "out" + juce::String(row), text); };
    split.state.setProperty("composerMidi_out1", rackNode::Trigger { rackNode::Trigger::controller, 32, 3 }.pack(), nullptr);
    require(split.sends(0).entries[0] == E { E::controller, 32, 3, 0 }, "D63 Sends: legacy packed state");
    split.state.setProperty("composerMidi_out1", juce::String(rackNode::Trigger { rackNode::Trigger::controller, 32, 3 }.pack()), nullptr);
    require(split.sends(0).entries[0] == E { E::controller, 32, 3, 0 }, "D63 Sends: XML legacy packed number stored as text");
    require(set(1, "F0,CC1:23,PR0:0:1,CH2,V50").wasOk(), "D63 Sends: compound edit");
    const auto savedState = split.state.createCopy();
    const auto undoName = history.getUndoDescription();
    require(set(1, "F0,CC1:128").failed() && split.state.isEquivalentTo(savedState) && history.getUndoDescription() == undoName,
        "D63 Sends: rejected edit preserves complete state and history");
    require(session.undo() && split.sends(0).entries[0].kind == E::controller && session.redo()
        && split.sends(0).count == 3, "D63 Sends: one undo restores the legacy value, redo restores all entries");
    require(session.setRackNodeText(rack, node.id, "trigger1", "D0").wasOk() && split.sends(0).entries[0].a == 29,
        "D63 Sends: explicit sequence is independent of Trigger");

    split.initialise({ {}, 48000, 64 });
    const std::vector<te::Plugin*> outlets { RackMidiChecks::plugin(rack, node.outputs[0].via), RackMidiChecks::plugin(rack, node.outputs[1].via) };
    for (auto* outlet : outlets) outlet->initialise({ {}, 48000, 64 });
    auto output = RackPerformanceChecks::split(split, outlets, { RackPerformanceChecks::on(5, 60, 87) });
    require(output[0].size() == 7 && output[1].isEmpty(), "D63 Sends: only the selected outlet receives the full sequence");
    require(output[0][0].isNoteOn() && output[0][0].getNoteNumber() == 29 && output[0][0].getVelocity() == 50
        && output[0][1].isNoteOff() && output[0][1].getNoteNumber() == 29
        && output[0][2].isController() && output[0][2].getControllerNumber() == 1 && output[0][2].getControllerValue() == 23
        && output[0][3].isController() && output[0][3].getControllerNumber() == 0 && output[0][3].getControllerValue() == 0
        && output[0][4].isController() && output[0][4].getControllerNumber() == 32
        && output[0][5].isProgramChange() && output[0][5].getProgramChangeNumber() == 0,
        "D63 Sends: written order, note pair, bank MSB/LSB then program before musical attack");
    for (int i = 0; i < 6; ++i) require(output[0][i].getChannel() == 2, "D63 Sends: CH controls every generated message");
    require(output[0][6].getChannel() == 5 && output[0][6].getVelocity() == 87, "D63 Sends: musical channel and velocity unchanged");
    output = RackPerformanceChecks::split(split, outlets, { RackPerformanceChecks::on(6, 62, 71) });
    require(output[0].size() == 1, "D63 Sends: explicit destination already initialized");
    output = RackPerformanceChecks::split(split, outlets, { RackPerformanceChecks::off(5, 60) });
    require(output[0].size() == 1 && output[0][0].getChannel() == 5 && output[0][0].isNoteOff(), "D63 Sends: musical release ownership unchanged");
    require(set(1, "CC11:10,F0").wasOk(), "D63 Sends: default channels");
    output = RackPerformanceChecks::split(split, outlets, { RackPerformanceChecks::on(5, 64, 80), RackPerformanceChecks::on(6, 65, 81), RackPerformanceChecks::on(5, 67, 82) });
    require(output[0].size() == 9 && output[0][0].isController() && output[0][0].getChannel() == 5
        && output[0][4].isController() && output[0][4].getChannel() == 6 && output[0][8].getNoteNumber() == 67,
        "D63 Sends: changed configuration reinitializes, each implicit destination has its own setup");

    // Publish rapidly while the single audio reader consumes snapshots: no mixed sequence is allowed.
    require(set(1, "F0,CC1:23,CH2,V50").wasOk(), "D63 Sends: publication fixture");
    std::atomic<bool> coherent { true }, go { false };
    std::thread audio([&]
    {
        while (!go.load()) std::this_thread::yield();
        for (int i = 0; i < 2000; ++i)
        {
            // Reset the setup using an all-notes-off marker without touching message-thread state.
            te::MidiMessageArray midi; midi.reserve(64); midi.isAllNotesOff = true;
            midi.addMidiMessage(RackPerformanceChecks::on(5, 60, 87), 0, {});
            juce::AudioBuffer<float> samples(2, 64);
            te::PluginRenderContext context(&samples, 0, 64, &midi, 0, {}, true, false, false, false);
            split.applyToBuffer(context);
            if (midi.size() != 4) { coherent = false; continue; }
            const bool a = midi.size() == 4 && midi[0].isNoteOn() && midi[0].getNoteNumber() == 29 && midi[0].getVelocity() == 50 && midi[2].isController() && midi[2].getControllerNumber() == 1 && midi[2].getControllerValue() == 23;
            const bool b = midi.size() == 4 && midi[0].isController() && midi[0].getControllerNumber() == 0 && midi[0].getControllerValue() == 12
                && midi[1].isController() && midi[1].getControllerNumber() == 32 && midi[1].getControllerValue() == 34 && midi[2].isProgramChange() && midi[2].getProgramChangeNumber() == 55;
            if ((!a && !b) || midi[0].getChannel() != (a ? 2 : 3) || midi[2].getChannel() != (a ? 2 : 3)
                || midi[3].getChannel() != 5 || midi[3].getVelocity() != 87) coherent = false;
        }
    });
    go = true;
    for (int i = 0; i < 200; ++i) set(1, i % 2 == 0 ? "PR12:34:56,CH3" : "F0,CC1:23,CH2,V50");
    audio.join();
    require(coherent, "D63 Sends: concurrent publication never tears a sequence or changes musical notes");

    require(set(1, "PR127:127:128,CH16").wasOk(), "D63 Sends: program upper boundary");
    split.reset();
    output = RackPerformanceChecks::split(split, outlets, { RackPerformanceChecks::on(1, 60, 99) });
    require(output[0].size() == 4 && output[0][2].getProgramChangeNumber() == 127 && output[0][0].getChannel() == 16,
        "D63 Sends: upper program boundary uses MIDI byte 127");
    require(session.setRackNodesBypassed(rack, { node.id }, true).wasOk(), "D63 Sends: bypass");
    te::MidiMessageArray bypassed; bypassed.addMidiMessage(RackPerformanceChecks::on(7, 60, 75), 0, {});
    juce::AudioBuffer<float> samples(2, 64);
    te::PluginRenderContext bypassContext(&samples, 0, 64, &bypassed, 0, {}, true, false, false, false);
    split.applyBypassedToBuffer(bypassContext);
    require(bypassed.size() == 1 && bypassed[0].getChannel() == 7 && bypassed[0].getVelocity() == 75, "D63 Sends: bypass emits no setup");
    require(session.setRackNodesBypassed(rack, { node.id }, false).wasOk(), "D63 Sends: enable");

    // The whole expansion must fit; never emit only the first half of an articulation setup.
    require(set(1, maximum.joinIntoString(",")).wasOk(), "D63 Sends: maximum setup");
    split.reset();
    te::MidiMessageArray full; full.reserve(midi::eventCapacity);
    for (int i = 0; i < midi::eventCapacity - 1; ++i) full.addMidiMessage(juce::MidiMessage::controllerEvent(1, 11, 10), 0, {});
    full.addMidiMessage(RackPerformanceChecks::on(1, 60, 100), 0, {});
    te::PluginRenderContext fullContext(&samples, 0, 64, &full, 0, {}, true, false, false, false);
    split.applyToBuffer(fullContext);
    require(full.isEmpty() && split.directionOverflow.exchange(false), "D63 Sends: capacity failure emits no partial setup or unconfigured attack");
    require(set(1, "F0,CC1:23,PR0:0:1,CH2,V50").wasOk(), "D63 Sends: restore complete config");
    const auto document = directory.getChildFile("CompoundSends.composer");
    require(session.save(document).wasOk() && session.open(document).wasOk()
        && session.rackNodeText(rack, node.id, "out1") == "F0,CC1:23,PR0:0:1,CH2,V50", "D63 Sends: document round trip");
    const auto preset = session.rackPreset(rack);
    juce::String replacement;
    require(session.loadRackPreset(session.trackIdentity(0), preset, {}, true, &replacement).wasOk(), "D63 Sends: rack preset round trip");
    auto newNode = *RackMidiChecks::node(*session.rack(replacement), rackNode::articulationType);
    require(session.rackNodeText(replacement, newNode.id, "out1") == "F0,CC1:23,PR0:0:1,CH2,V50", "D63 Sends: preset retains complete data");
    require(session.setRackNodeText(replacement, newNode.id, "out2", "CC11:10,CH4").wasOk()
        && session.removeArticulationRow(replacement, newNode.id, 0).wasOk()
        && session.rackNodeText(replacement, newNode.id, "out1") == "CC11:10,CH4"
        && session.undo() && session.rackNodeText(replacement, newNode.id, "out1").startsWith("F0,"),
        "D63 Sends: row removal moves the whole config; undo restores both rows");
    auto& imported = dynamic_cast<rackNode::ArticulationSplitNode&>(*RackMidiChecks::plugin(replacement, newNode.id));
    imported.state.setProperty("composerMidi_out1", "F0,PR999:0:1", nullptr);
    require(session.validateArticulationPlayback().failed() && session.play().failed()
        && session.rackNodeText(replacement, newNode.id, "out1") == "F0,PR999:0:1", "D63 Sends: invalid imported text retained and transport refused");
    imported.initialise({ {}, 48000, 64 });
    auto invalid = RackMidiChecks::run(imported, { RackPerformanceChecks::on(1, 60, 100) });
    require(invalid.isEmpty() && session.takeArticulationPlaybackError().contains("invalid Sends"), "D63 Sends: invalid config cannot emit a partial prefix and reports outside callback");
}
}
