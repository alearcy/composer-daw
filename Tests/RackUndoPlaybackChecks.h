#pragma once
// D59: a rack brought back by undo plays again. Tracktion's plugin cache kept the rack instance that still held the
// removed RackType, so after undo (and redo) of a rack's removal the instance was silent; the patched
// PluginCache (cmake/TracktionMidiSafety.cmake) replaces such a stale instance. The redo of a rack also rebuilt its
// macro list while the old one was alive (the EditItem patch). Included after FreezePlaybackChecks.h, whose sine
// instrument it reuses with renderBuffer and partsOn.

namespace
{
te::Edit& rackUndoEdit() { return *te::Engine::getEngines()[0]->getActiveEdits().getEdits()[0]; }

float rackUndoPeak(double rate)
{
    rackUndoEdit().getTransport().freePlaybackContext();
    const auto mix = renderBuffer(rackUndoEdit(), rate, 512, 1.0);
    return mix.getMagnitude(0, 0, mix.getNumSamples());
}
}

void checkRackUndoPlayback()
{
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("D59RackUndo-" + juce::Uuid().toString());
    folder.createDirectory();
    composer::ProjectSession session(folder.getChildFile("Settings"));
    auto& engine = *te::Engine::getEngines()[0];
    const auto device = engine.getDeviceManager().getSampleRate();
    const double rate = device > 0 ? device : 48000.0;
    engine.getPluginManager().createPluginInstance = [](const juce::PluginDescription& d, double, int, juce::String&)
        -> std::unique_ptr<juce::AudioPluginInstance>
    { return d.isInstrument ? std::make_unique<FreezeSineInstrument>() : nullptr; };
    juce::PluginDescription synth;
    FreezeSineInstrument().fillInPluginDescription(synth);

    const auto track = session.trackIdentity(0);
    for (const auto& p : partsOn(session, 0)) check(session.deleteParts({ p }).wasOk(), "D59 rack undo: a clean track");
    const auto beat = rackUndoEdit().tempoSequence.toBeats(te::TimePosition::fromSeconds(1.0)).inBeats();
    check(session.addParts({ { 0, 0, beat } }).wasOk(), "D59 rack undo: a part");
    std::vector<juce::ValueTree> added;
    check(session.selectPart(partsOn(session, 0).front()) && session.addNotes({ { 0, beat, 69, 100 } }, added).wasOk(), "D59 rack undo: a note");
    check(session.selectTrack(0) && session.loadInstrument(synth).wasOk(), "D59 rack undo: a sine instrument");
    for (int i = 0; i < 100 && session.isLoadingInstrument(); ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
    check(session.wrapInstrumentInRack(track).wasOk(), "D59 rack undo: the instrument in an instrument rack");
    const auto rack = session.instrumentRack(track);
    check(rack.isNotEmpty(), "D59 rack undo: the instrument rack");
    const auto playing = rackUndoPeak(rate);
    check(playing > 0.01f, ("D59 rack undo: the rack plays: " + juce::String(playing)).toRawUTF8());

    check(session.deleteRack(rack).wasOk() && rackUndoPeak(rate) < 1.0e-6f, "D59 rack undo: deleting the rack silences it");
    check(session.undo() && session.instrumentRack(track).isNotEmpty(), "D59 rack undo: undo brings the rack back");
    const auto restored = rackUndoPeak(rate);
    check(std::abs(restored - playing) < 0.01f * playing, ("D59 rack undo: the restored rack plays: " + juce::String(restored)).toRawUTF8());
    check(session.redo() && rackUndoPeak(rate) < 1.0e-6f, "D59 rack undo: redo deletes it again");
    check(session.undo() && std::abs(rackUndoPeak(rate) - playing) < 0.01f * playing, "D59 rack undo: a second undo plays again");

    engine.getPluginManager().createPluginInstance = {};
    folder.deleteRecursively();
}
