#pragma once
#include "RackMidiChecks.h"
#include "RackModulatorNodes.h"

// D59.4: LFO, Envelope and Pump nodes, mod cables (model, loop refusal, undo, save), and the
// modulated value Tracktion computes for a target.
namespace composer
{
struct RackModulationChecks
{
using M = RackMidiChecks;

static void block(te::Plugin& p, juce::AudioBuffer<float>& audio, std::initializer_list<juce::MidiMessage> messages = {})
{
    te::MidiMessageArray midi;
    for (const auto& m : messages) midi.addMidiMessage(m, 0.0, {});
    te::PluginRenderContext context(&audio, 0, audio.getNumSamples(), &midi, 0.0, {}, false, false, false, false);
    p.applyToBuffer(context);
}
static float value(te::Plugin& p) { return dynamic_cast<modulation::Output&>(p).modulationValue(); }
static bool near(double a, double b, double tolerance = 1.0e-3) { return std::abs(a - b) <= tolerance; }
static const ProjectSession::RackNode* byID(const ProjectSession::Rack& rack, const juce::String& id)
{
    for (auto& n : rack.nodes) if (n.id == id) return &n;
    return nullptr;
}
static juce::String add(ProjectSession& session, const juce::String& rack, const char* type)
{
    const auto before = session.rack(rack)->nodes.size();
    require(session.addRackNode(rack, type, { 0.4f, 0.4f }).wasOk() && session.rack(rack)->nodes.size() == before + 1, (juce::String("D59.4: add ") + type).toRawUTF8());
    return session.rack(rack)->nodes[before - 1].id; // before Rack Out
}

static void runModel(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("Modulation"));
    const auto track = session.trackIdentity(0);
    require(session.addRack(track).wasOk(), "D59.4: an insert rack");
    const auto id = session.racks(track).front().id;
    const auto lfo = add(session, id, rackNode::lfoType);
    const auto envelope = add(session, id, rackNode::envelopeType);
    const auto pump = add(session, id, rackNode::pumpType);
    const auto gain = add(session, id, rackNode::gainType);
    auto rack = *session.rack(id);
    const auto& in = rack.nodes.front();
    require(in.outputs.size() == 3 && in.outputs[2].name == "SC" && in.outputs[2].sidechain && in.outputs[2].first == 3,
        "D59.4: Rack In has a sidechain output on Tracktion pins 3-4");
    const auto* l = byID(rack, lfo);
    const auto* e = byID(rack, envelope);
    const auto* p = byID(rack, pump);
    require(l->modulator && e->modulator && p->modulator && !byID(rack, gain)->modulator, "D59.4: modulators are marked, other nodes not");
    require(l->inputs.size() == 1 && l->inputs[0].midi && l->outputs.empty(), "D59.4: the LFO takes MIDI (retrigger) and has no audio pins");
    require(e->inputs.size() == 2 && e->inputs[0].midi && e->inputs[1].name == "Audio" && e->outputs.empty(), "D59.4: the Envelope takes MIDI and audio");
    require(p->inputs.size() == 3 && p->inputs[1].name == "Audio" && p->inputs[2].name == "Sidechain" && p->inputs[2].sidechain
        && p->outputs.size() == 1 && p->outputs[0].name == "Out", "D59.4: the Pump has audio, sidechain and MIDI in, audio out");
    require(session.connectRack(id, { ProjectSession::rackInput, 2, pump, 2, false }).wasOk(), "D59.4: Rack In's SC feeds the Pump's sidechain");
    require(M::typeOf(id)->getInputNames().size() == 5, "D59.4: the rack has its two sidechain inputs");

    // ---- Mod cables -----------------------------------------------------------------
    require(session.modulate(id, lfo, gain, "gain").wasOk(), "D59.4: an LFO modulates the Gain");
    auto mods = session.modulations(id);
    require(mods.size() == 1 && mods[0].source == lfo && mods[0].node == gain && mods[0].parameter == "gain" && near(mods[0].amount, 0.5)
        && mods[0].label == "Gain" + juce::String::fromUTF8(" › ") + "Gain" && mods[0].sourceName == "LFO", "D59.4: the cable is listed, 50 % to start");
    require(session.undo() && session.modulations(id).empty() && session.redo() && session.modulations(id).size() == 1, "D59.4: a mod cable is one undo step");
    auto change = session.modulations(id)[0];
    change.amount = -0.3;
    change.curve = ProjectSession::MacroCurve::exponential;
    change.invert = true;
    require(session.setModulation(id, change).wasOk(), "D59.4: amount, curve and invert");
    mods = session.modulations(id);
    require(near(mods[0].amount, -0.3) && mods[0].curve == ProjectSession::MacroCurve::exponential && mods[0].invert, "D59.4: the edit is kept");
    require(session.undo() && near(session.modulations(id)[0].amount, 0.5) && !session.modulations(id)[0].invert, "D59.4: the edit is one undo step");
    change.amount = 3.0;
    require(session.setModulation(id, change).wasOk() && near(session.modulations(id)[0].amount, 1.0), "D59.4: the amount clamps to 100 %");

    require(!session.canModulate(id, lfo, lfo, "depth"), "D59.4: a modulator cannot modulate itself");
    require(!session.canModulate(id, lfo, gain, ProjectSession::nodePower), "D59.4: a node's power is not a mod target");
    require(!session.canModulate(id, gain, lfo, "depth"), "D59.4: only modulators modulate");
    require(session.modulate(id, envelope, lfo, "depth").wasOk(), "D59.4: an Envelope modulates the LFO's depth");
    require(!session.canModulate(id, lfo, envelope, "attack") && session.modulate(id, lfo, envelope, "attack").failed(),
        "D59.4: a cable closing a modulation loop is refused");
    // Review 2026-11-04: macros and the morph take no mod cables.
    const auto macros = session.macros(id);
    require(!session.canModulate(id, lfo, macros[1].id, macros[1].id) && session.modulate(id, lfo, macros[1].id, macros[1].id).failed(),
        "D59.4: a macro is not a mod target");
    require(session.modulate(id, lfo, pump, "release").wasOk(), "D59.4: an LFO modulates the Pump's release");

    // ---- Removal ---------------------------------------------------------------------
    const auto before = session.modulations(id).size();
    require(session.removeRackNodes(id, { lfo }).wasOk(), "D59.4: delete the LFO");
    for (const auto& m : session.modulations(id)) require(m.source != lfo && m.node != lfo, "D59.4: its mod cables, out and in, go with it");
    require(session.modulations(id).size() == before - 3, "D59.4: the other cables stay"); // LFO -> Gain, LFO -> Pump, Envelope -> LFO
    require(session.undo() && session.modulations(id).size() == before, "D59.4: undo brings the node and its cables back");
    require(session.unmodulate(id, lfo, gain, "gain").wasOk() && session.modulations(id).size() == before - 1
        && session.undo() && session.modulations(id).size() == before, "D59.4: a cable removed alone, undoable");

    // ---- Settings ---------------------------------------------------------------------
    require(session.setRackNodeValue(id, lfo, "shape", rackNode::LfoNode::custom).wasOk() && session.rackNodeValue(id, lfo, "shape") == rackNode::LfoNode::custom,
        "D59.4: the LFO shape");
    require(session.setRackNodeText(id, lfo, "points", "0:0:0;0.25:1:0.5;1:-1:0").wasOk()
        && session.rackNodeText(id, lfo, "points").startsWith("0.0000:0.0000"), "D59.4: custom points");
    require(session.setRackNodeText(id, lfo, "points", "0.5:1").failed() && session.setRackNodeText(id, lfo, "points", "x").failed(),
        "D59.4: a shape needs two points");
    require(session.setRackNodeValue(id, pump, "lookahead", 40).wasOk() && near(M::plugin(id, pump)->getLatencySeconds(), 0.004),
        "D59.4: the Pump's lookahead is its reported latency");
    require(session.setRackNodeValue(id, pump, "lookahead", 101).failed(), "D59.4: lookahead stops at 10 ms");

    // ---- Save and reopen -------------------------------------------------------------
    const auto file = directory.getChildFile("Modulation.composer");
    const auto saved = session.modulations(id).size();
    require(session.save(file).wasOk() && session.open(file).wasOk(), "D59.4: save and reopen");
    juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
    require(session.modulations(id).size() == saved && session.rackNodeValue(id, lfo, "shape") == rackNode::LfoNode::custom
        && session.rackNodeText(id, lfo, "points").contains("0.2500:1.0000"), "D59.4: cables and settings survive a reopen");
}

// The engine side: what a modulated parameter becomes, and what it saves.
static void runEngine(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("ModulationEngine"));
    const auto track = session.trackIdentity(0);
    require(session.addRack(track).wasOk(), "D59.4 engine: a rack");
    const auto id = session.racks(track).front().id;
    const auto lfo = add(session, id, rackNode::lfoType);
    const auto second = add(session, id, rackNode::lfoType);
    const auto gain = add(session, id, rackNode::gainType);
    require(session.setRackNodeValue(id, gain, "gain", -6.0).wasOk(), "D59.4 engine: Gain at -6 dB");
    for (const auto& node : { lfo, second })
    {
        require(session.setRackNodeValue(id, node, "shape", rackNode::LfoNode::square).wasOk() && session.setRackNodeValue(id, node, "sync", 0).wasOk(),
            "D59.4 engine: a free square LFO");
        M::plugin(id, node)->initialise({ {}, 48000.0, 64 });
    }
    require(session.modulate(id, lfo, gain, "gain").wasOk(), "D59.4 engine: modulate the Gain");
    auto change = session.modulations(id)[0];
    change.amount = 0.25;
    require(session.setModulation(id, change).wasOk(), "D59.4 engine: 25 %");
    juce::AudioBuffer<float> audio(2, 64);
    auto& node = *M::plugin(id, lfo);
    block(node, audio);
    require(near(value(node), 1.0), "D59.4 engine: a square starts high");
    auto parameter = M::plugin(id, gain)->getAutomatableParameterByID("gain");
    const auto range = parameter->getValueRange();
    const auto base = (-6.0 - range.getStart()) / range.getLength();
    parameter->updateFromAutomationSources({});
    require(near(parameter->getCurrentValue(), range.getStart() + (base + 0.25) * range.getLength(), 0.01), "D59.4 engine: base + 25 % of the range");
    auto view = session.modulationView(id, gain, "gain");
    require(view && near(view->base, base, 0.002) && near(view->low, base - 0.25, 0.002) && near(view->high, base + 0.25, 0.002)
        && near(session.rackNodeValue(id, gain, "gain"), -6.0, 0.05), "D59.4 engine: the knob shows the base, the arc the swing");

    // Bypassed, a modulator adds nothing.
    require(session.setRackNodesBypassed(id, { lfo }, true).wasOk(), "D59.4 engine: bypass the LFO");
    parameter->updateFromAutomationSources({});
    require(near(parameter->getCurrentValue(), -6.0, 0.01), "D59.4 engine: a bypassed modulator adds nothing");
    require(session.setRackNodesBypassed(id, { lfo }, false).wasOk(), "D59.4 engine: back on");

    // Two sources add up and clamp at the range's top.
    require(session.modulate(id, second, gain, "gain").wasOk(), "D59.4 engine: a second LFO");
    for (auto& m : session.modulations(id)) { m.amount = 0.9; require(session.setModulation(id, m).wasOk(), "D59.4 engine: 90 %"); }
    block(*M::plugin(id, second), audio);
    parameter->updateFromAutomationSources({});
    require(near(parameter->getCurrentValue(), range.getEnd(), 0.01), "D59.4 engine: two sources add up and clamp");

    // Invert and the curves.
    require(near(modulation::contribution(1.0f, true, 0.5f, 0, true), -0.5) && near(modulation::contribution(0.5f, false, 1.0f, 2, false), 0.25)
        && near(modulation::contribution(0.4f, false, 1.0f, 4, false), 0.0) && near(modulation::contribution(0.0f, true, 1.0f, 0, false), 0.0),
        "D59.4 engine: invert, exponential, step and the bipolar centre");

    // The stored value is the base, not the swing, so a save keeps -6 dB.
    juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
    require(near(static_cast<double>(M::plugin(id, gain)->state.getProperty("composerGainDb")), -6.0, 0.01),
        "D59.4 engine: a modulated control stores its base");
}

static void runDsp(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("ModulationDsp"));
    const auto track = session.trackIdentity(0);
    require(session.addRack(track).wasOk(), "D59.4 DSP: a rack");
    const auto id = session.racks(track).front().id;
    const auto lfoID = add(session, id, rackNode::lfoType);
    const auto envID = add(session, id, rackNode::envelopeType);
    const auto pumpID = add(session, id, rackNode::pumpType);
    auto& lfo = *M::plugin(id, lfoID);
    auto& env = *M::plugin(id, envID);
    auto& pump = *M::plugin(id, pumpID);
    for (auto* p : { &lfo, &env, &pump }) p->initialise({ {}, 48000.0, 480 });
    juce::AudioBuffer<float> audio(4, 480);

    // LFO: a free sine at 25 Hz is a quarter cycle in 480 samples at 48 kHz.
    require(session.setRackNodeValue(id, lfoID, "sync", 0).wasOk() && session.setRackNodeValue(id, lfoID, "rate", 25.0).wasOk(), "D59.4 DSP: 25 Hz");
    block(lfo, audio);
    require(near(value(lfo), 1.0, 0.01), "D59.4 DSP: a sine peaks a quarter cycle in");
    require(session.setRackNodeValue(id, lfoID, "depth", 0.5).wasOk(), "D59.4 DSP: depth 50 %");
    block(lfo, audio);
    require(near(value(lfo), 0.0, 0.01), "D59.4 DSP: half a cycle in, at the centre");
    require(session.setRackNodeValue(id, lfoID, "retrigger", rackNode::LfoNode::onNote).wasOk(), "D59.4 DSP: retrigger on note");
    block(lfo, audio, { juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100) });
    require(near(value(lfo), 0.5, 0.01), "D59.4 DSP: a note restarts the cycle");
    require(session.setRackNodeValue(id, lfoID, "shape", rackNode::LfoNode::custom).wasOk()
        && session.setRackNodeText(id, lfoID, "points", "0:-1:0;0.25:1:0;1:-1:0").wasOk(), "D59.4 DSP: a custom shape peaking at 1/4");
    block(lfo, audio, { juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100) });
    require(near(value(lfo), 0.5, 0.02), "D59.4 DSP: the custom shape's peak, at depth");
    require(near(rackNode::LfoNode::customAt(rackNode::LfoNode::parsePoints("0:0:1;1:1:0").data(), 2, 0.5f), 0.0625, 1.0e-3),
        "D59.4 DSP: a bent segment eases in");
    // Synced: 1/4 at 120 bpm is 0.5 s, so 480 samples are 1/50 of a cycle.
    require(session.setRackNodeValue(id, lfoID, "sync", 1).wasOk() && session.setRackNodeValue(id, lfoID, "rateIndex", 4).wasOk()
        && session.setRackNodeValue(id, lfoID, "shape", rackNode::LfoNode::sawUp).wasOk() && session.setRackNodeValue(id, lfoID, "depth", 1.0).wasOk(),
        "D59.4 DSP: a synced 1/4 saw");
    block(lfo, audio, { juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100) });
    require(near(value(lfo), -1.0 + 2.0 / 50.0, 0.01), "D59.4 DSP: synced to the project tempo while stopped");

    // Envelope: Follow on a full-scale input settles at depth; ADSR from MIDI.
    require(session.setRackNodeValue(id, envID, "mode", rackNode::EnvelopeNode::follow).wasOk(), "D59.4 DSP: Follow");
    for (int i = 0; i < 20; ++i) { for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill(audio.getWritePointer(c), 1.0f, 480); block(env, audio); }
    require(near(value(env), 0.8, 0.01), "D59.4 DSP: Follow reaches the input's level, at depth");
    require(audio.getMagnitude(0, 0, 480) == 0.0f, "D59.4 DSP: the Envelope passes no audio on");
    require(session.setRackNodeValue(id, envID, "mode", rackNode::EnvelopeNode::adsr).wasOk() && session.setRackNodeValue(id, envID, "trigger", 1).wasOk()
        && session.setRackNodeValue(id, envID, "attack", 1.0).wasOk() && session.setRackNodeValue(id, envID, "decay", 2.0).wasOk()
        && session.setRackNodeValue(id, envID, "sustain", 0.5).wasOk() && session.setRackNodeValue(id, envID, "release", 2.0).wasOk()
        && session.setRackNodeValue(id, envID, "depth", 1.0).wasOk(), "D59.4 DSP: a fast ADSR from MIDI");
    audio.clear();
    block(env, audio, { juce::MidiMessage::noteOn(1, 60, (juce::uint8) 100) });
    require(near(value(env), 0.5, 0.01), "D59.4 DSP: a note-on runs to the sustain");
    block(env, audio, { juce::MidiMessage::noteOff(1, 60) });
    require(near(value(env), 0.0, 0.01), "D59.4 DSP: its note-off releases");
    require(session.setRackNodeValue(id, envID, "trigger", 0).wasOk() && session.setRackNodeValue(id, envID, "threshold", -12.0).wasOk(),
        "D59.4 DSP: an audio trigger at -12 dB");
    env.reset(); // the Follow test above left the detector at full scale
    for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill(audio.getWritePointer(c), 0.1f, 480); // -20 dB
    block(env, audio);
    require(near(value(env), 0.0, 0.01), "D59.4 DSP: under the threshold nothing fires");
    for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill(audio.getWritePointer(c), 0.5f, 480); // -6 dB
    block(env, audio);
    require(near(value(env), 0.5, 0.02), "D59.4 DSP: over it the envelope fires");

    // Pump: a MIDI note ducks by the depth at once (no attack), and recovers after its release.
    require(session.setRackNodeValue(id, pumpID, "trigger", rackNode::PumpNode::midiNote).wasOk() && session.setRackNodeValue(id, pumpID, "attack", 0.0).wasOk()
        && session.setRackNodeValue(id, pumpID, "release", 100.0).wasOk(), "D59.4 DSP: a MIDI pump");
    audio.clear();
    for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill(audio.getWritePointer(c), 1.0f, 480);
    block(pump, audio, { juce::MidiMessage::noteOn(1, 36, (juce::uint8) 100) });
    require(near(audio.getSample(0, 1), juce::Decibels::decibelsToGain(-12.0f), 0.01) && audio.getSample(0, 479) > audio.getSample(0, 1),
        "D59.4 DSP: the note ducks by -12 dB and the release begins");
    require(value(pump) > 0.5f, "D59.4 DSP: the mod output follows the duck");
    for (int i = 0; i < 12; ++i) { for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill(audio.getWritePointer(c), 1.0f, 480); block(pump, audio); }
    require(near(audio.getSample(0, 479), 1.0, 1.0e-3) && near(value(pump), 0.0), "D59.4 DSP: after the release, full level");
    require(session.setRackNodeValue(id, pumpID, "note", 38).wasOk(), "D59.4 DSP: only D1");
    block(pump, audio, { juce::MidiMessage::noteOn(1, 36, (juce::uint8) 100) });
    require(near(value(pump), 0.0), "D59.4 DSP: another note does not pump");
    // Sidechain: a hit on channels 3-4 ducks.
    require(session.setRackNodeValue(id, pumpID, "trigger", rackNode::PumpNode::sidechainHit).wasOk(), "D59.4 DSP: a sidechain pump");
    audio.clear();
    audio.setSample(2, 10, 0.9f);
    block(pump, audio);
    require(value(pump) > 0.5f && audio.getMagnitude(2, 0, 480) == 0.0f, "D59.4 DSP: a sidechain hit ducks; the sidechain is not passed on");
    // Grid: a 1/4 grid at 120 bpm fires every 24000 samples at 48 kHz, from the clock's start.
    require(session.setRackNodeValue(id, pumpID, "trigger", rackNode::PumpNode::grid).wasOk(), "D59.4 DSP: a grid pump");
    pump.initialise({ {}, 48000.0, 480 });
    audio.clear();
    block(pump, audio);
    require(value(pump) > 0.5f, "D59.4 DSP: the grid fires on the beat");
}

static void runSnapshots(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("Snapshots"));
    const auto track = session.trackIdentity(0);
    require(session.addRack(track).wasOk(), "D59.4 snapshots: a rack");
    const auto id = session.racks(track).front().id;
    const auto nodes = session.rack(id)->nodes.size();
    const auto macros = session.macros(id);
    const auto knob = macros[0].id, toggle = macros[1].id;
    require(session.setMorph(id, 0.5).failed() && session.snapshots(id).node.isEmpty(), "D59.4 snapshots: no morph before a Store");
    require(session.setMacroKind(id, toggle, ProjectSession::MacroKind::toggle).wasOk(), "D59.4 snapshots: macro 2 is a toggle");
    require(session.setMacroValue(id, knob, 0.2).wasOk() && session.setMacroValue(id, toggle, 0.0).wasOk() && session.storeSnapshot(id, false).wasOk(),
        "D59.4 snapshots: store A");
    const auto s = session.snapshots(id);
    require(s.node.isNotEmpty() && s.storedA && !s.storedB && session.rack(id)->nodes.size() == nodes, "D59.4 snapshots: A kept on a hidden node");
    require(session.undo() && session.snapshots(id).node.isEmpty() && session.redo() && session.snapshots(id).storedA, "D59.4 snapshots: Store is one undo step");
    require(session.setMacroValue(id, knob, 0.8).wasOk() && session.setMacroValue(id, toggle, 1.0).wasOk() && session.storeSnapshot(id, true).wasOk(),
        "D59.4 snapshots: store B");
    require(session.setMorph(id, 0.25).wasOk() && near(session.macro(id, knob)->value, 0.35) && near(session.macro(id, toggle)->value, 0.0),
        "D59.4 snapshots: a quarter of the way, knobs between, toggles still at A");
    require(session.setMorph(id, 0.5).wasOk() && near(session.macro(id, knob)->value, 0.5) && near(session.macro(id, toggle)->value, 1.0),
        "D59.4 snapshots: half way, the toggle switches to B");
    require(session.undo() && near(session.snapshots(id).morph, 0.25) && near(session.macro(id, knob)->value, 0.35), "D59.4 snapshots: a morph move is one undo step");
    require(session.setMacroValue(id, knob, 0.9).wasOk(), "D59.4 snapshots: a hand move");
    session.followMorphs();
    require(near(session.macro(id, knob)->value, 0.9), "D59.4 snapshots: a hand-moved macro keeps its value while the morph stands");
    require(session.setMorph(id, 1.0).wasOk() && near(session.macro(id, knob)->value, 0.8), "D59.4 snapshots: until the morph moves");
    require(session.mapMacro(id, knob, s.node, "morph").failed(), "D59.4 snapshots: no macro maps the morph");

    const auto lfo = add(session, id, rackNode::lfoType);
    require(session.setRackNodeValue(id, lfo, "shape", rackNode::LfoNode::square).wasOk() && session.setRackNodeValue(id, lfo, "sync", 0).wasOk()
        && session.setMorph(id, 0.0).wasOk(), "D59.4 snapshots: an LFO");
    require(!session.canModulate(id, lfo, s.node, "morph") && session.modulate(id, lfo, s.node, "morph").failed(), "D59.4 snapshots: the morph is not a mod target");

    // Pinned, the morph joins the macro lane.
    require(session.setMorphPinned(id, true).wasOk() && session.hasPinnedMacros(track), "D59.4 snapshots: pin the morph");
    const auto pinned = session.pinnedMacros(track);
    require(!pinned.empty() && pinned.back().second.id == ProjectSession::morphMacro && pinned.back().second.name == "Morph", "D59.4 snapshots: the lane shows it");
    require(session.setMacroValue(id, ProjectSession::morphMacro, 1.0).wasOk()
        && near(session.macro(id, knob)->value, 0.8) && near(session.snapshots(id).morph, 1.0), "D59.4 snapshots: the lane's morph moves the macros");

    const auto file = directory.getChildFile("Snapshots.composer");
    require(session.save(file).wasOk() && session.open(file).wasOk(), "D59.4 snapshots: save and reopen");
    const auto again = session.snapshots(id);
    require(again.storedA && again.storedB && again.pinned && near(again.morph, 1.0) && near(session.macro(id, knob)->value, 0.8),
        "D59.4 snapshots: A, B, the morph and its pin survive a reopen");
}

// D59.4 review 3: fold state of nodes and racks (saved with the rack, never an undo step), and the macro
// modulations of documents saved before review 2, dropped on open.
static void runFolding(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("Folding"));
    const auto track = session.trackIdentity(0);
    require(session.addRack(track).wasOk() && session.addRack(track).wasOk(), "D59.4 fold: two insert racks");
    const auto racks = session.racks(track);
    require(!racks[0].folded && racks[1].folded, "D59.4 fold: without a stored state only the track's first rack is open");
    const auto id = racks[0].id, second = racks[1].id;
    const auto lfo = add(session, id, rackNode::lfoType);
    const auto gain = add(session, id, rackNode::gainType);
    require(session.modulate(id, lfo, gain, "gain").wasOk(), "D59.4 fold: an LFO modulates the Gain");
    require(session.setRackNodesFolded(id, { gain }, true).wasOk() && byID(*session.rack(id), gain)->folded && !byID(*session.rack(id), lfo)->folded,
        "D59.4 fold: a node folds on its own");
    require(session.setRackFolded(second, false).wasOk() && session.setRackFolded(id, true).wasOk()
        && session.racks(track)[0].folded && !session.racks(track)[1].folded, "D59.4 fold: each rack keeps its own fold state");
    require(session.undo() && session.modulations(id).empty() && byID(*session.rack(id), gain)->folded && session.racks(track)[0].folded,
        "D59.4 fold: folding is not an undo step (undo takes the mod cable, the folds stay)");
    require(session.redo() && session.modulations(id).size() == 1, "D59.4 fold: redo brings the mod cable back");
    // A modulation on a macro, as documents saved before review 2 could hold.
    auto stale = M::plugin(id, gain)->state.getChildWithName(te::IDs::MODIFIERASSIGNMENTS).getChildWithName(modulation::assignmentType).createCopy();
    require(stale.isValid(), "D59.4 fold: the Gain's assignment to copy");
    auto macroList = M::typeOf(id)->getMacroParameterList()->state.getOrCreateChildWithName(te::IDs::MODIFIERASSIGNMENTS, nullptr);
    macroList.appendChild(stale, nullptr);
    const auto file = directory.getChildFile("Folding.composer");
    require(session.save(file).wasOk() && session.open(file).wasOk(), "D59.4 fold: save and reopen");
    juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
    require(!M::typeOf(id)->getMacroParameterList()->state.getChildWithName(te::IDs::MODIFIERASSIGNMENTS).getChildWithName(modulation::assignmentType).isValid()
        && session.modulations(id).size() == 1, "D59.4 fold: an old macro modulation is gone after the reopen, the node's stays");
    const auto reopened = session.racks(session.trackIdentity(0));
    require(reopened.size() == 2 && byID(*session.rack(id), gain)->folded && !byID(*session.rack(id), lfo)->folded && reopened[0].folded && !reopened[1].folded,
        "D59.4 fold: node and rack folds survive a reopen");
}

static void run(const juce::File& directory)
{
    runFolding(directory);
    runModel(directory);
    runEngine(directory);
    runDsp(directory);
    runSnapshots(directory);
}
};
}
