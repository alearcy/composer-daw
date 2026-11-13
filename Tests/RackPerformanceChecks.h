#pragma once
#include "RackMidiChecks.h"

// D59.3b: Articulation Split, Range Guard, CC Remap and Arpeggiator: model, DSP, and renders where an
// advanced articulation output plays a clip note early.
namespace composer
{
struct RackPerformanceChecks
{
using M = RackMidiChecks;

static juce::MidiMessage on(int ch, int note, int vel) { return juce::MidiMessage::noteOn(ch, note, (juce::uint8) vel); }
static juce::MidiMessage off(int ch, int note) { return juce::MidiMessage::noteOff(ch, note); }

// One block through a split and its outlets: what each output gets.
static std::vector<te::MidiMessageArray> split(te::Plugin& parent, const std::vector<te::Plugin*>& outlets, std::initializer_list<juce::MidiMessage> messages)
{
    te::MidiMessageArray midi;
    for (const auto& m : messages) midi.addMidiMessage(m, 0.0, {});
    juce::AudioBuffer<float> audio(2, 64);
    te::PluginRenderContext context(&audio, 0, 64, &midi, 0.0, {}, true, false, true, false);
    if (parent.isEnabled()) parent.applyToBuffer(context);
    std::vector<te::MidiMessageArray> outputs;
    for (auto* outlet : outlets)
    {
        te::MidiMessageArray copy;
        copy.copyFrom(midi);
        te::PluginRenderContext each(&audio, 0, 64, &copy, 0.0, {}, true, false, true, false);
        outlet->applyToBuffer(each);
        outputs.push_back(std::move(copy));
    }
    return outputs;
}
static bool notes(const te::MidiMessageArray& out, std::initializer_list<int> pitches)
{
    std::vector<int> found;
    for (const auto& m : out) if (m.isNoteOn()) found.push_back(m.getNoteNumber());
    return found == std::vector<int>(pitches);
}
static int noteOffs(const te::MidiMessageArray& out)
{
    int count = 0;
    for (const auto& m : out) if (m.isNoteOff()) ++count;
    return count;
}

static void runModel(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("PerformanceRacks"));
    const auto track = session.trackIdentity(0);
    require(session.addRack(track).wasOk(), "D59.3b: an insert rack");
    const auto insert = session.racks(track).front().id;
    for (const auto* type : { rackNode::articulationType, rackNode::rangeGuardType, rackNode::ccRemapType, rackNode::arpeggiatorType })
        require(session.addRackNode(insert, type, {}).failed(), "D59.3b: the new MIDI nodes are refused in an insert rack");
    require(session.addInstrumentRack(track).wasOk(), "D59.3b: an instrument rack");
    const auto id = session.instrumentRack(track);

    // ---- Articulation Split ----------------------------------------------------
    require(session.addRackNode(id, rackNode::articulationType, { 0.3f, 0.5f }).wasOk(), "D59.3b: an Articulation Split");
    auto rack = *session.rack(id);
    auto* art = M::node(rack, rackNode::articulationType);
    require(art != nullptr && art->outputs.size() == 2 && art->outputs[0].name == "Legato" && art->outputs[1].name == "Staccato"
        && art->outputs[0].midi && M::outlets(id) == 2, "D59.3b: two rows to start, Legato and Staccato, one MIDI pin each");
    const auto artID = art->id;
    require(session.rackNodeText(id, artID, "trigger1") == "C0" && session.rackNodeText(id, artID, "trigger2") == juce::String::fromUTF8("C#0"),
        "D59.3b: default keyswitches from C0");
    require(session.setRackNodeValue(id, artID, "rows", 4).wasOk() && M::outlets(id) == 4 && session.rack(id)->nodes.size() == 3,
        "D59.3b: four rows, four hidden outlets");
    require(session.undo() && M::outlets(id) == 2 && session.redo() && M::outlets(id) == 4, "D59.3b: the row count is one undo step");
    require(session.setRackNodeValue(id, artID, "rows", 17).failed() && session.setRackNodeValue(id, artID, "rows", 0).failed(), "D59.3b: 1 to 16 rows");
    require(session.setRackNodeText(id, artID, "name3", "Pizzicato").wasOk() && session.setRackNodeText(id, artID, "trigger3", "CC32 = 3").wasOk()
        && session.rackNodeText(id, artID, "trigger3") == "CC32" + juce::String::fromUTF8(" · ") + "3", "D59.3b: a CC trigger with its value");
    require(session.setRackNodeText(id, artID, "trigger4", "pc 5").wasOk() && session.rackNodeText(id, artID, "trigger4") == "PC 5",
        "D59.3b: a program trigger, 1-128");
    require(session.setRackNodeText(id, artID, "trigger4", "C0").failed() && session.rackNodeText(id, artID, "trigger4") == "PC 5",
        "D59.3b: a trigger another row uses is refused");
    require(session.setRackNodeText(id, artID, "trigger4", "CC200 1").failed() && session.setRackNodeText(id, artID, "name4", " ").failed(),
        "D59.3b: invalid triggers and empty names are refused");
    require(session.setRackNodeText(id, artID, "trigger4", "Ch 2").wasOk() && session.rackNodeText(id, artID, "trigger4") == "Ch 2",
        "D59.3b: a channel trigger");
    rack = *session.rack(id);
    require(M::node(rack, rackNode::articulationType)->outputs[2].name == "Pizzicato", "D59.3b: the row's name labels its output pin");
    require(session.undo() && session.rackNodeText(id, artID, "trigger4") == "PC 5", "D59.3b: a trigger edit is one undo step");
    require(session.setRackNodeValue(id, artID, "advance1", 250).wasOk() && session.rackValueText(id, artID, "advance1", 250) == "250 ms"
        && session.setRackNodeValue(id, artID, "advance1", 900).wasOk() && session.rackNodeValue(id, artID, "advance1") == 500,
        "D59.3b: advance in ms, 0-500");
    require(session.setRackNodeValue(id, artID, "advance1", 250).wasOk(), "D59.3b: Legato 250 ms early");
    const auto macro = session.macros(id).front().id;
    require(session.mapMacro(id, macro, artID, "articulation").wasOk(), "D59.3b: a macro maps the active articulation");

    // ---- Range Guard -------------------------------------------------------------
    require(session.addRackNode(id, rackNode::rangeGuardType, { 0.5f, 0.2f }).wasOk(), "D59.3b: a Range Guard");
    const auto guardID = M::node(*session.rack(id), rackNode::rangeGuardType)->id;
    const auto violin = rackNode::RangeGuardNode::presetNames().indexOf("Violin");
    require(session.setRackNodeValue(id, guardID, "preset", violin).wasOk() && session.rackNodeValue(id, guardID, "low") == 55
        && session.rackNodeValue(id, guardID, "high") == 103 && session.rackNodeValue(id, guardID, "preset") == violin,
        "D59.3b: the Violin preset sets G2-G6 (as it sounds)");
    require(!session.instrumentRange(track).has_value(), "D59.3b: a Range Guard off the MIDI path marks nothing");
    require(session.connectRack(id, { ProjectSession::rackInput, 0, guardID, 0 }).wasOk() && session.instrumentRange(track) == std::pair<int, int> { 55, 103 },
        "D59.3b: the first Range Guard on the path gives the piano roll its range");
    require(session.setRackNodeValue(id, guardID, "low", 58).wasOk() && session.rackNodeValue(id, guardID, "preset") == 0,
        "D59.3b: typed limits make the preset Custom");

    // ---- CC Remap -------------------------------------------------------------------
    require(session.addRackNode(id, rackNode::ccRemapType, { 0.5f, 0.8f }).wasOk(), "D59.3b: a CC Remap");
    const auto remapID = M::node(*session.rack(id), rackNode::ccRemapType)->id;
    require(session.setRackNodeText(id, remapID, "map", "1>11 2>21").wasOk() && M::node(*session.rack(id), rackNode::ccRemapType)->listRows == 2,
        "D59.3b: two rows");
    require(session.setRackNodeText(id, remapID, "map", "1>11 1>21").failed() && session.rackNodeText(id, remapID, "map") == "1>11 2>21",
        "D59.3b: a source CC appears in one row only");
    require(session.setRackNodeText(id, remapID, "map", "1>11 2>21 64>66").wasOk() && session.undo()
        && session.rackNodeText(id, remapID, "map") == "1>11 2>21", "D59.3b: a row added is one undo step");

    // ---- Arpeggiator ------------------------------------------------------------------
    require(session.addRackNode(id, rackNode::arpeggiatorType, { 0.7f, 0.5f }).wasOk(), "D59.3b: an Arpeggiator");
    const auto arpID = M::node(*session.rack(id), rackNode::arpeggiatorType)->id;
    require(session.setRackNodeValue(id, arpID, "order", rackNode::ArpeggiatorNode::zigzag).wasOk()
        && session.setRackNodeValue(id, arpID, "steps", 12).wasOk() && session.setRackNodeValue(id, arpID, "steps", 17).failed()
        && session.setRackNodeValue(id, arpID, "tie3", 1).wasOk() && session.setRackNodeValue(id, arpID, "velocity2", 0.5).wasOk(),
        "D59.3b: order, steps 1-16, ties and step velocities");

    // ---- Save and reopen -----------------------------------------------------------------
    const auto file = directory.getChildFile("PerformanceRacks.composer");
    require(session.save(file).wasOk() && session.open(file).wasOk(), "D59.3b: save and reopen");
    const auto again = session.instrumentRack(session.trackIdentity(0));
    rack = *session.rack(again);
    require(M::node(rack, rackNode::articulationType)->outputs.size() == 4 && M::outlets(again) == 4
        && session.rackNodeText(again, artID, "name3") == "Pizzicato" && session.rackNodeText(again, artID, "trigger4") == "PC 5"
        && session.rackNodeValue(again, artID, "advance1") == 250, "D59.3b: rows, names, triggers and advances return");
    require(session.rackNodeValue(again, guardID, "low") == 58 && session.rackNodeText(again, remapID, "map") == "1>11 2>21"
        && session.rackNodeValue(again, arpID, "steps") == 12 && session.rackNodeValue(again, arpID, "tie3") == 1
        && std::abs(session.rackNodeValue(again, arpID, "velocity2") - 0.5) < 1e-4 && session.macro(again, macro)->mappings.size() == 1,
        "D59.3b: range, CC rows, steps and the articulation mapping return");
}

static void runDsp(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("PerformanceDsp"));
    const auto track = session.trackIdentity(0);
    require(session.addInstrumentRack(track).wasOk(), "D59.3b DSP: an instrument rack");
    const auto id = session.instrumentRack(track);
    for (const auto* type : { rackNode::articulationType, rackNode::rangeGuardType, rackNode::ccRemapType })
        require(session.addRackNode(id, type, {}).wasOk(), "D59.3b DSP: nodes");
    const auto rack = *session.rack(id);
    const te::PluginInitialisationInfo info { {}, 48000.0, 64 };
    for (auto* p : M::typeOf(id)->getPlugins()) p->initialise(info);

    // Articulation Split, no clip feed: everything plays at once.
    const auto* art = M::node(rack, rackNode::articulationType);
    const auto artID = art->id;
    auto& parent = *M::plugin(id, artID);
    const std::vector<te::Plugin*> rows { M::plugin(id, art->outputs[0].via), M::plugin(id, art->outputs[1].via) };
    require(session.setRackNodeText(id, artID, "trigger2", "CC32 3").wasOk(), "D59.3b DSP: Staccato on CC32 = 3");
    auto out = split(parent, rows, { on(1, 60, 100) });
    require(notes(out[0], { 24, 60 }) && notes(out[1], {}), "D59.3b DSP: the first row plays by default, its keyswitch (C0) first");
    out = split(parent, rows, { juce::MidiMessage::controllerEvent(1, 32, 3), on(1, 62, 100) });
    require(notes(out[0], {}) && notes(out[1], { 62 }) && out[1].size() == 2 && out[1][0].isController() && out[1][0].getControllerValue() == 3,
        "D59.3b DSP: a CC trigger switches, is eaten, and goes out again just before the next note");
    out = split(parent, rows, { off(1, 60), off(1, 62) });
    require(noteOffs(out[0]) == 1 && noteOffs(out[1]) == 1, "D59.3b DSP: note-offs follow their note-ons, even across a switch");
    out = split(parent, rows, { juce::MidiMessage::controllerEvent(1, 32, 4), juce::MidiMessage::controllerEvent(1, 1, 90) });
    require(out[0].size() == 2 && out[1].size() == 2, "D59.3b DSP: other controllers reach every output");
    out = split(parent, rows, { on(1, 24, 100), on(1, 64, 100) });
    require(notes(out[0], { 24, 64 }) && notes(out[1], {}), "D59.3b DSP: the C0 keyswitch latches Legato and goes out before its note");
    out = split(parent, rows, { on(1, 26, 100) });
    require(notes(out[0], { 26 }), "D59.3b DSP: a note in the keyswitch range matching no row passes as a note; no second keyswitch");
    split(parent, rows, { off(1, 24), off(1, 26) });
    require(session.setRackNodeValue(id, artID, "articulation", 1).wasOk(), "D59.3b DSP: automation picks Staccato");
    out = split(parent, rows, { on(1, 65, 100) });
    require(notes(out[1], { 65 }) && notes(out[0], {}), "D59.3b DSP: the parameter switches from the next note-on");
    out = split(parent, rows, { off(1, 64), off(1, 65) });
    require(noteOffs(out[0]) == 1 && noteOffs(out[1]) == 1, "D59.3b DSP: a held note is never cut by a switch");
    require(session.setRackNodeText(id, artID, "trigger2", "Ch 3").wasOk() && session.setRackNodeValue(id, artID, "articulation", 0).wasOk(),
        "D59.3b DSP: Staccato on channel 3, Legato active");
    out = split(parent, rows, { on(3, 67, 100), on(1, 69, 100) });
    require(notes(out[1], { 67 }) && notes(out[0], { 24, 69 }), "D59.3b DSP: a channel trigger routes its own notes and sends no keyswitch");
    split(parent, rows, { off(3, 67), off(1, 69) });
    // Keyswitch out: typed apart from the trigger, or none.
    require(session.rackNodeText(id, artID, "out1") == "C0" && session.rackNodeText(id, artID, "out2").isEmpty(),
        "D59.3b DSP: Out follows the trigger until typed (a channel sends none)");
    require(session.setRackNodeText(id, artID, "out1", "Ch 2").failed(), "D59.3b DSP: a channel is no keyswitch out");
    require(session.setRackNodeText(id, artID, "out2", "D0").wasOk() && session.setRackNodeText(id, artID, "out1", "").wasOk(),
        "D59.3b DSP: Legato sends none, Staccato D0");
    out = split(parent, rows, { on(3, 71, 100), on(1, 72, 100) });
    require(notes(out[1], { 26, 71 }) && notes(out[0], { 72 }), "D59.3b DSP: each note after a switch takes its own row's keyswitch, none for Legato");
    split(parent, rows, { off(3, 71), off(1, 72) });
    require(session.setRackNodeText(id, artID, "out1", "C0").wasOk(), "D59.3b DSP: Legato sends C0 again");
    require(session.setRackNodesBypassed(id, { artID }, true).wasOk(), "D59.3b DSP: bypass the split");
    out = split(parent, rows, { on(1, 24, 100) });
    require(notes(out[0], { 24 }) && notes(out[1], { 24 }), "D59.3b DSP: a bypassed split passes everything to every output");
    require(session.setRackNodesBypassed(id, { artID }, false).wasOk(), "D59.3b DSP: split back on");

    // Range Guard: G2 (55) to G6 (103); then a range under an octave.
    const auto guardID = M::node(rack, rackNode::rangeGuardType)->id;
    auto& guard = *M::plugin(id, guardID);
    require(session.setRackNodeValue(id, guardID, "low", 55).wasOk() && session.setRackNodeValue(id, guardID, "high", 103).wasOk(), "D59.3b DSP: range");
    require(M::single(M::run(guard, { on(1, 40, 100) }), 1, 64, 100), "D59.3b DSP: a low note folds up to the nearest octave inside");
    require(M::single(M::run(guard, { off(1, 40) }), 1, 64, -1), "D59.3b DSP: its note-off follows");
    require(M::single(M::run(guard, { on(1, 110, 100) }), 1, 98, 100) && M::single(M::run(guard, { on(1, 70, 100) }), 1, 70, 100),
        "D59.3b DSP: a high note folds down; one inside is untouched");
    require(session.setRackNodeValue(id, guardID, "low", 60).wasOk() && session.setRackNodeValue(id, guardID, "high", 65).wasOk(), "D59.3b DSP: a narrow range");
    require(M::single(M::run(guard, { on(1, 50, 100) }), 1, 62, 100) && M::single(M::run(guard, { on(1, 55, 100) }), 1, 60, 100),
        "D59.3b DSP: no octave fits: the nearest limit");

    // CC Remap: CC1 → CC11, CC64 untouched.
    const auto remapID = M::node(rack, rackNode::ccRemapType)->id;
    auto& remap = *M::plugin(id, remapID);
    require(session.setRackNodeText(id, remapID, "map", "1>11").wasOk(), "D59.3b DSP: CC1 → CC11");
    const auto remapped = M::run(remap, { juce::MidiMessage::controllerEvent(2, 1, 77), juce::MidiMessage::controllerEvent(2, 64, 127), on(2, 60, 90) });
    require(remapped.size() == 3 && remapped[0].getControllerNumber() == 11 && remapped[0].getControllerValue() == 77 && remapped[0].getChannel() == 2
        && remapped[1].getControllerNumber() == 64 && remapped[2].isNoteOn(), "D59.3b DSP: the source is replaced, the value and the rest pass");
}

// The Arpeggiator on a stopped transport (free clock at the project tempo): 120 bpm, 1/16 = 6000 samples at 48 kHz.
static std::vector<std::pair<int, int>> arpeggiate(te::Plugin& arp, std::initializer_list<int> held, int blocks)
{
    std::vector<std::pair<int, int>> ons;
    arp.reset();
    for (int b = 0; b < blocks; ++b)
    {
        te::MidiMessageArray midi;
        if (b == 0) for (auto pitch : held) midi.addMidiMessage(on(1, pitch, 100), 0.0, {});
        juce::AudioBuffer<float> audio(2, 512);
        te::PluginRenderContext context(&audio, 0, 512, &midi, 0.0, {}, false, false, false, false);
        arp.applyToBuffer(context);
        for (const auto& m : midi)
            if (m.isNoteOn()) ons.push_back({ b * 512 + juce::roundToInt(m.getTimeStamp() * 48000.0), m.getNoteNumber() });
    }
    return ons;
}

static void runArpeggiator(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("PerformanceArp"));
    const auto track = session.trackIdentity(0);
    require(session.addInstrumentRack(track).wasOk(), "D59.3b arp: an instrument rack");
    const auto id = session.instrumentRack(track);
    require(session.addRackNode(id, rackNode::arpeggiatorType, {}).wasOk(), "D59.3b arp: an Arpeggiator");
    const auto arpID = M::node(*session.rack(id), rackNode::arpeggiatorType)->id;
    auto& arp = *M::plugin(id, arpID);
    arp.initialise({ {}, 48000.0, 512 });
    const auto pitches = [](const std::vector<std::pair<int, int>>& ons, size_t count)
    {
        std::vector<int> p;
        for (size_t i = 0; i < std::min(count, ons.size()); ++i) p.push_back(ons[i].second);
        return p;
    };
    auto ons = arpeggiate(arp, { 60, 64, 67 }, 80);
    require(ons.size() >= 6 && pitches(ons, 4) == std::vector<int> { 60, 64, 67, 60 } && ons[0].first == 0 && ons[1].first == 6000
        && ons[3].first == 18000, "D59.3b arp: up, 1/16 on the project grid with the transport stopped");
    require(session.setRackNodeValue(id, arpID, "order", rackNode::ArpeggiatorNode::upDown).wasOk(), "D59.3b arp: up-down");
    require(pitches(arpeggiate(arp, { 60, 64, 67 }, 80), 7) == std::vector<int> { 60, 64, 67, 67, 64, 60, 60 }, "D59.3b arp: Repeat strikes the turns twice");
    require(session.setRackNodeValue(id, arpID, "ends", 1).wasOk()
        && pitches(arpeggiate(arp, { 60, 64, 67 }, 80), 5) == std::vector<int> { 60, 64, 67, 64, 60 }, "D59.3b arp: Once strikes them once");
    require(session.setRackNodeValue(id, arpID, "order", rackNode::ArpeggiatorNode::zigzag).wasOk()
        && pitches(arpeggiate(arp, { 60, 62, 64, 65 }, 80), 5) == std::vector<int> { 60, 64, 62, 65, 64 }, "D59.3b arp: zigzag, up two and back one");
    require(session.setRackNodeValue(id, arpID, "order", rackNode::ArpeggiatorNode::up).wasOk() && session.setRackNodeValue(id, arpID, "octaves", 1).wasOk()
        && pitches(arpeggiate(arp, { 60, 64 }, 80), 5) == std::vector<int> { 60, 64, 72, 76, 60 }, "D59.3b arp: two octaves up");
    require(session.setRackNodeValue(id, arpID, "octaves", 0).wasOk() && session.setRackNodeValue(id, arpID, "rest2", 1).wasOk(), "D59.3b arp: a rest on step 2");
    ons = arpeggiate(arp, { 60, 64, 67 }, 80);
    require(ons.size() >= 2 && ons[1].first == 12000 && ons[1].second == 64, "D59.3b arp: the rest leaves its step silent, the next note follows");
    require(session.setRackNodeValue(id, arpID, "rest2", 0).wasOk() && session.setRackNodeValue(id, arpID, "mode", rackNode::ArpeggiatorNode::chord).wasOk()
        && session.setRackNodeValue(id, arpID, "strum", 10).wasOk(), "D59.3b arp: chord mode, 10 ms strum");
    ons = arpeggiate(arp, { 60, 64, 67 }, 30);
    require(ons.size() >= 6 && ons[0] == std::pair<int, int> { 0, 60 } && ons[1] == std::pair<int, int> { 480, 64 } && ons[2] == std::pair<int, int> { 960, 67 }
        && ons[3].first == 6000, "D59.3b arp: the whole chord on every step, strummed upward");
    require(session.setRackNodeValue(id, arpID, "mode", rackNode::ArpeggiatorNode::bassChord).wasOk() && session.setRackNodeValue(id, arpID, "strum", 0).wasOk(),
        "D59.3b arp: bass + chord");
    ons = arpeggiate(arp, { 60, 64, 67 }, 30);
    require(ons.size() >= 3 && ons[0] == std::pair<int, int> { 0, 60 } && ons[1].first == 6000 && ons[1].second == 64 && ons[2].second == 67,
        "D59.3b arp: the bass alone, then the rest of the chord");

    // A slower rate while notes are held keeps playing at once on the new grid.
    require(session.setRackNodeValue(id, arpID, "mode", rackNode::ArpeggiatorNode::notes).wasOk(), "D59.3b arp: notes mode");
    arp.reset();
    std::vector<int> after;
    for (int b = 0; b < 100; ++b)
    {
        if (b == 40) require(session.setRackNodeValue(id, arpID, "rate", 2).wasOk(), "D59.3b arp: rate to 1/4 while playing");
        te::MidiMessageArray midi;
        if (b == 0) for (auto pitch : { 60, 64, 67 }) midi.addMidiMessage(on(1, pitch, 100), 0.0, {});
        juce::AudioBuffer<float> audio(2, 512);
        te::PluginRenderContext context(&audio, 0, 512, &midi, 0.0, {}, false, false, false, false);
        arp.applyToBuffer(context);
        for (const auto& m : midi) if (m.isNoteOn() && b >= 40) after.push_back(b * 512 + juce::roundToInt(m.getTimeStamp() * 48000.0));
    }
    require(after.size() >= 2 && after[0] == 24000 && after[1] == 48000, "D59.3b arp: after a slower rate the next 1/4 steps still play");
}

// A render: In → Articulation Split, Legato (250 ms early) → a synth → Out; Staccato unconnected.
static juce::AudioBuffer<float> renderArticulations(const juce::File& directory, const juce::String& name, bool keyswitchToStaccato, int& rate,
                                                    bool repeatedPitch = false)
{
    ProjectSession session(directory.getChildFile(name));
    auto& edit = M::liveEdit();
    const auto track = session.trackIdentity(0);
    require(session.addInstrumentRack(track).wasOk(), "D59.3b render: an instrument rack");
    const auto id = session.instrumentRack(track);
    auto* type = M::typeOf(id);
    auto synth = edit.getPluginCache().createNewPlugin(te::FourOscPlugin::xmlTypeName, {});
    require(synth != nullptr && type->addPlugin(synth, { 0.7f, 0.5f }, false), "D59.3b render: a test synth");
    require(session.addRackNode(id, rackNode::articulationType, { 0.3f, 0.5f }).wasOk(), "D59.3b render: an Articulation Split");
    const auto artID = M::node(*session.rack(id), rackNode::articulationType)->id;
    require(session.disconnectRack(id, { { ProjectSession::rackInput, 0, ProjectSession::rackOutput, 0 },
                                         { ProjectSession::rackInput, 1, ProjectSession::rackOutput, 1 } }).wasOk(), "D59.3b render: no passthrough");
    const auto synthID = synth->itemID.toString();
    require(session.connectRack(id, { ProjectSession::rackInput, 0, artID, 0 }).wasOk() && session.connectRack(id, { artID, 0, synthID, 0 }).wasOk()
        && session.connectRack(id, { synthID, 0, ProjectSession::rackOutput, 1 }).wasOk(), "D59.3b render: In → Legato → synth → Out");
    require(session.setRackNodeValue(id, artID, "advance1", 250).wasOk(), "D59.3b render: Legato 250 ms early");
    auto* audioTrack = te::getAudioTracks(edit)[0];
    auto clip = audioTrack->insertMIDIClip({ te::TimePosition(), te::TimePosition::fromSeconds(4.0) }, nullptr);
    require(clip != nullptr, "D59.3b render: a MIDI part");
    const auto beats = edit.tempoSequence.getBpmAt(te::TimePosition()) / 60.0; // beats per second
    // A note at 0.1 s (its early start falls before the start: at once) and one at 1.5 s (early: 1.25 s).
    clip->getSequence().addNote(60, te::BeatPosition::fromBeats(0.1 * beats), te::BeatDuration::fromBeats(0.3 * beats), 100, 0, nullptr);
    clip->getSequence().addNote(64, te::BeatPosition::fromBeats(1.5 * beats), te::BeatDuration::fromBeats(0.3 * beats), 100, 0, nullptr);
    if (keyswitchToStaccato)
        clip->getSequence().addNote(25, te::BeatPosition::fromBeats(1.0 * beats), te::BeatDuration::fromBeats(0.1 * beats), 100, 0, nullptr);
    // The same pitch again, read ahead before the first one's note-off plays and ending well after it.
    if (repeatedPitch)
        for (const auto [start, length] : { std::pair { 2.0, 0.4 }, std::pair { 2.6, 0.9 } })
            clip->getSequence().addNote(67, te::BeatPosition::fromBeats(start * beats), te::BeatDuration::fromBeats(length * beats), 100, 0, nullptr);
    const auto file = directory.getChildFile(name + ".wav");
    file.deleteFile();
    require(te::Renderer::renderToFile(edit, file, false), "D59.3b render: render the edit");
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    require(reader != nullptr, "D59.3b render: read it back");
    juce::AudioBuffer<float> buffer(2, static_cast<int>(reader->lengthInSamples));
    reader->read(&buffer, 0, buffer.getNumSamples(), 0, true, true);
    rate = static_cast<int>(reader->sampleRate);
    return buffer;
}

static void runRender(const juce::File& directory)
{
    int rate = 48000;
    auto buffer = renderArticulations(directory, "ArticulationAdvance", false, rate);
    const auto level = [&](const juce::AudioBuffer<float>& b, double from, double to)
    { return b.getMagnitude(0, static_cast<int>(from * rate), static_cast<int>((to - from) * rate)); };
    require(buffer.getNumSamples() >= 2 * rate, "D59.3b render: long enough");
    require(level(buffer, 0.0, 0.05) > 0.01f, "D59.3b render: a note due before its advance plays at once from the start");
    require(level(buffer, 0.9, 1.22) < 1e-4f && level(buffer, 1.27, 1.45) > 0.01f, "D59.3b render: the Legato note plays 250 ms early");
    buffer = renderArticulations(directory, "ArticulationRepeat", false, rate, true);
    require(buffer.getNumSamples() >= static_cast<int>(3.95 * rate) && level(buffer, 2.5, 3.1) > 0.01f && level(buffer, 3.7, 3.95) < 1e-4f,
            "D59.3b render: a repeated pitch ends at its own note-off, not held by the earlier note's");
    buffer = renderArticulations(directory, "ArticulationSwitch", true, rate);
    require(level(buffer, 1.2, 1.9) < 1e-4f, "D59.3b render: a clip keyswitch moves the next note to the unconnected Staccato");
}

// Removing one articulation row: its output and cables go, later rows move up with theirs.
static void runRemoveRow(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("ArticulationRemove"));
    const auto track = session.trackIdentity(0);
    require(session.addInstrumentRack(track).wasOk(), "D59.3b remove row: an instrument rack");
    const auto id = session.instrumentRack(track);
    require(session.addRackNode(id, rackNode::articulationType, { 0.3f, 0.5f }).wasOk(), "D59.3b remove row: a split");
    const auto artID = M::node(*session.rack(id), rackNode::articulationType)->id;
    require(session.setRackNodeValue(id, artID, "rows", 3).wasOk() && session.setRackNodeText(id, artID, "name3", "Pizzicato").wasOk()
        && session.setRackNodeText(id, artID, "trigger3", "D0").wasOk() && session.setRackNodeText(id, artID, "out3", "CC32 9").wasOk()
        && session.setRackNodeValue(id, artID, "advance3", 120).wasOk() && session.setRackNodeValue(id, artID, "articulation", 2).wasOk(),
        "D59.3b remove row: three rows, Pizzicato active");
    require(session.addRackNode(id, rackNode::transposeType, { 0.6f, 0.3f }).wasOk() && session.addRackNode(id, rackNode::transposeType, { 0.6f, 0.7f }).wasOk(),
        "D59.3b remove row: two targets");
    std::vector<juce::String> targets;
    const auto withTargets = *session.rack(id);
    for (const auto& n : withTargets.nodes) if (n.type == rackNode::transposeType) targets.push_back(n.id);
    require(targets.size() == 2 && session.connectRack(id, { artID, 1, targets[0], 0 }).wasOk() && session.connectRack(id, { artID, 2, targets[1], 0 }).wasOk(),
        "D59.3b remove row: Staccato and Pizzicato cabled");
    const auto cabled = [&](int pin)
    {
        const auto rack = *session.rack(id);
        for (const auto& cable : rack.cables) if (cable.source == artID && cable.sourcePin == pin && cable.dest == targets[(size_t) pin - 1]) return true;
        return false;
    };
    require(cabled(1) && cabled(2), "D59.3b remove row: both cables there");
    require(session.removeArticulationRow(id, artID, 1).wasOk(), "D59.3b remove row: remove Staccato");
    const auto removed = *session.rack(id);
    const auto* art = M::node(removed, rackNode::articulationType);
    require(art->outputs.size() == 2 && M::outlets(id) == 2 && art->outputs[0].name == "Legato" && art->outputs[1].name == "Pizzicato",
        "D59.3b remove row: Pizzicato moves up to the second output");
    require(session.rackNodeText(id, artID, "trigger2") == "D0" && session.rackNodeText(id, artID, "out2").startsWith("CC32")
        && session.rackNodeValue(id, artID, "advance2") == 120 && session.rackNodeValue(id, artID, "articulation") == 1,
        "D59.3b remove row: its trigger, keyswitch, advance and the active row follow it");
    const auto pizzicatoCable = [&]
    {
        const auto rack = *session.rack(id);
        for (const auto& cable : rack.cables) if (cable.source == artID && cable.sourcePin == 1 && cable.dest == targets[1]) return true;
        return false;
    };
    const auto after = *session.rack(id);
    require(pizzicatoCable() && std::none_of(after.cables.begin(), after.cables.end(), [&](const auto& c) { return c.dest == targets[0]; }),
        "D59.3b remove row: Staccato's cable went, Pizzicato's moved with it");
    require(session.undo() && M::outlets(id) == 3 && session.rackNodeText(id, artID, "name2") == "Staccato" && cabled(1) && cabled(2),
        "D59.3b remove row: one undo step brings it all back");
    require(session.removeArticulationRow(id, artID, 0).wasOk() && session.removeArticulationRow(id, artID, 0).wasOk()
        && session.removeArticulationRow(id, artID, 0).failed(), "D59.3b remove row: the last row stays");
}

static void runSingleSplit(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("D63SingleSplit"));
    const auto track = session.trackIdentity(0);
    require(session.addInstrumentRack(track).wasOk(), "D63: create instrument rack");
    const auto id = session.instrumentRack(track);
    require(session.canAddArticulationSplit(id), "D63: empty track permits a Split");
    require(session.addRackNode(id, rackNode::articulationType, {}).wasOk(), "D63: first Split");
    const auto artID = M::node(*session.rack(id), rackNode::articulationType)->id;
    require(!session.canAddArticulationSplit(id), "D63: occupied track disables creation");
    require(session.setRackNodesBypassed(id, { artID }, true).wasOk(), "D63: bypass first Split");
    const auto before = session.rackPreset(id);
    juce::StringArray created { "unchanged" };
    const auto duplicate = session.duplicateRackNodes(id, { artID }, &created);
    require(duplicate.failed() && duplicate.getErrorMessage() == "This track already has an Articulation Split."
        && created == juce::StringArray { "unchanged" } && before.isEquivalentTo(session.rackPreset(id)),
        "D63: duplicate is rejected before changing state or returned selection");
    require(session.addRackNode(id, rackNode::articulationType, {}).failed(), "D63: bypass does not free the slot");
    require(session.undo() && !M::node(*session.rack(id), rackNode::articulationType)->bypassed,
        "D63: rejected edits add no undo step");
    const auto preset = session.rackPreset(id);
    juce::String replacement = "unchanged";
    require(session.loadRackPreset(track, preset, {}, true, &replacement).wasOk(), "D63: replacing the sole Split is allowed");
    require(!session.rack(id).has_value(), "D63: replaced rack leaves the track");
    const auto newID = session.instrumentRack(track);
    const auto newArt = M::node(*session.rack(newID), rackNode::articulationType)->id;
    auto effectPreset = session.rackPreset(newID);
    effectPreset.setProperty("kind", "effect", nullptr);
    const auto rackCount = session.racks(track).size();
    replacement = "unchanged";
    require(session.loadRackPreset(track, effectPreset, {}, false, &replacement).failed()
        && replacement == "unchanged" && session.racks(track).size() == rackCount,
        "D63: a second Split across rack slots is rejected atomically");
    require(session.addTrack().wasOk(), "D63: another track");
    const auto second = session.selectedTrackIdentity();
    require(session.addInstrumentRack(second).wasOk(), "D63: another instrument rack");
    const auto secondRack = session.instrumentRack(second);
    require(session.canAddArticulationSplit(secondRack)
        && session.addRackNode(secondRack, rackNode::articulationType, {}).wasOk(),
        "D63: another track may create its own Split directly");
    const auto validTrack = session.trackPreset(track);
    auto invalidTrack = validTrack.createCopy();
    auto trackTree = invalidTrack.getChildWithName(te::IDs::TRACK);
    for (auto plugin : trackTree)
        if (plugin.hasType(te::IDs::PLUGIN) && plugin[te::IDs::type].toString() == te::RackInstance::xmlTypeName)
        {
            auto copy = plugin.createCopy();
            copy.setProperty(te::IDs::id, "999999", nullptr);
            trackTree.appendChild(copy, nullptr);
            break;
        }
    const auto tracksBefore = session.trackNames().size();
    require(session.loadTrackPreset(invalidTrack, 0).failed() && session.trackNames().size() == tracksBefore,
        "D63: invalid track import preserves the document");
    require(session.loadTrackPreset(validTrack, 0).wasOk(), "D63: a Split on a different imported track is allowed");
    const auto document = directory.getChildFile("D63SingleSplit.composer");
    require(session.save(document).wasOk(), "D63: save valid document");
    auto xml = juce::XmlDocument::parse(projectPackage::editFile(document));
    auto state = juce::ValueTree::fromXml(*xml);
    auto savedTrack = state.getChildWithName(te::IDs::TRACK);
    for (auto plugin : savedTrack)
        if (plugin.hasType(te::IDs::PLUGIN) && plugin[te::IDs::type].toString() == te::RackInstance::xmlTypeName)
        {
            auto copy = plugin.createCopy();
            copy.setProperty(te::IDs::id, "999998", nullptr);
            savedTrack.appendChild(copy, nullptr);
            break;
        }
    require(state.createXml()->writeTo(projectPackage::editFile(document)), "D63: malformed project fixture");
    const auto retained = session.trackIdentity(0);
    require(session.open(document).failed() && session.trackIdentity(0) == retained, "D63: reject invalid project without replacing the current edit");
    require(session.removeRackNodes(newID, { newArt }).wasOk() && session.canAddArticulationSplit(newID),
        "D63: removing the Split frees the slot");
}

static void run(const juce::File& directory)
{
    runSingleSplit(directory);
    runModel(directory);
    runRemoveRow(directory);
    runDsp(directory);
    runArpeggiator(directory);
    runRender(directory);
}
};
}
