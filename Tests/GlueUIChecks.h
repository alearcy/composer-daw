#pragma once
#include "GainCurveUIChecks.h"

namespace composer
{
// D79 in the real window: the two commands (registry, defaults, availability), the tool from its command, the
// Glue stroke across a MIDI, an audio, a hybrid and a one-part track (the board 1 snapshot), Glue Parts on audio
// parts through the render bar, the hybrid question (board 2) and its Cancel, and Glue to Audio.
struct GlueUIChecks
{
    using UI = AudioEditingUIChecks;
    static void run(const juce::File& directory, const juce::File& renders)
    {
        juce::PluginDescription harp;
        HeldNoteInstrument().fillInPluginDescription(harp);
        harp.name = "Harp instrument";

        const auto sources = directory.getChildFile("GlueUISources");
        sources.createDirectory();
        MainComponent main(directory.getChildFile("GlueUI"));
        main.setSize(1400, 900);
        auto& session = main.session;
        require(session.newComposition().wasOk(), "D79 UI fixture");
        auto& engine = *tracktion::Engine::getEngines()[0];
        engine.getPluginManager().createPluginInstance = [](const juce::PluginDescription&, double, int, juce::String&)
            -> std::unique_ptr<juce::AudioPluginInstance> { return std::make_unique<HeldNoteInstrument>(); };
        // Registry: both commands, their default keys, Glue Parts unavailable with nothing to glue.
        require(main.commands.find(command::arrangementGlue) != nullptr && main.commands.find(command::glueParts) != nullptr,
                "D79 UI: the Glue tool and Glue Parts are registered");
        require(main.commands.shortcut(command::arrangementGlue).isNotEmpty() && main.commands.shortcut(command::glueParts).isNotEmpty(),
                "D79 UI: both have their default keys");
        require(!main.commands.enabled(command::glueParts), "D79 UI: Glue Parts is unavailable with nothing to glue");

        const auto track = [&](bool audio, const juce::String& name, juce::Colour colour)
        {
            require((audio ? session.addAudioTrack() : session.addTrack()).wasOk() && session.renameTrack(session.selectedTrackIdentity(), name).wasOk()
                    && session.setTrackColour(session.selectedTrackIdentity(), colour).wasOk(), "D79 UI: a track");
            return session.selectedTrackIdentity();
        };
        const auto violins = track(false, "Violins I", juce::Colour(0xff5e8f62));
        const auto cello = track(true, "Solo Cello", juce::Colour(0xffa8703a));
        const auto harpTrack = track(false, "Harp", juce::Colour(0xff4a6ba8));
        const auto choir = track(false, "Choir", juce::Colour(0xff8a6aa0));
        const auto big = trackHeight::presets[3];
        require(session.setTrackHeights({ { violins, big }, { cello, big }, { harpTrack, big }, { choir, big } }).wasOk(), "D79 UI: Big rows");
        const auto index = [&](const juce::ValueTree& t) { return UI::indexOf(session, t); };
        require(session.addParts({ { index(violins), 1, 8 }, { index(violins), 9, 8 }, { index(violins), 20, 8 },
                                   { index(harpTrack), 3, 10 }, { index(choir), 4, 12 } }).wasOk(), "D79 UI: MIDI parts");
        main.importAudioFiles({ AudioEditingChecks::writeWave(sources.getChildFile("Cello take 2.wav"), 48000, 1, 4.0, 0.4f) }, cello, 2);
        UI::settle(main);
        main.importAudioFiles({ AudioEditingChecks::writeWave(sources.getChildFile("Cello take 5.wav"), 48000, 1, 4.0, 0.4f) }, cello, 12);
        UI::settle(main);
        main.importAudioFiles({ AudioEditingChecks::writeWave(sources.getChildFile("Harp gliss.wav"), 48000, 2, 4.0, 0.4f) }, harpTrack, 14);
        UI::settle(main);
        main.refresh();
        UI::loadWaveforms(main);

        // The tool from its command; the stroke across four tracks.
        require(main.commands.invoke(command::arrangementGlue) && main.arrangement.currentTool() == Arrangement::Tool::glue, "D79 UI: J arms the Glue tool");
        auto& view = main.arrangement.timelineView();
        const auto centre = [&](const juce::ValueTree& part)
        {
            for (const auto& p : session.parts()) if (p.identity == part) return main.arrangement.partBounds(p).getCentre();
            return juce::Point<float>();
        };
        const auto on = [&](const juce::ValueTree& t)
        {
            std::vector<juce::ValueTree> list;
            for (const auto& p : session.parts()) if (session.trackIdentity(p.track) == t) list.push_back(p.identity);
            return list;
        };
        const auto vln = on(violins), cel = on(cello), hrp = on(harpTrack), chr = on(choir);
        require(vln.size() == 3 && cel.size() == 2 && hrp.size() == 2 && chr.size() == 1, "D79 UI: the fixture's parts");
        const auto mods = juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier);
        view.mouseDown(UI::event(view, centre(vln[0]), mods));
        for (const auto& target : { vln[1], cel[0], cel[1], hrp[0], hrp[1], chr[0] }) view.mouseDrag(UI::event(view, centre(target), mods));
        if (renders != juce::File())
        {
            renders.createDirectory();
            UI::write(main.arrangement.createComponentSnapshot(UI::rowsArea(main, { violins, cello, harpTrack, choir }).expanded(0, 4)),
                      renders.getChildFile("glue-stroke.png"));
            UI::write(main.arrangement.createComponentSnapshot({ 0, 0, main.arrangement.getWidth(), 28 }), renders.getChildFile("glue-tool-row.png"));
        }
        // Release: the hybrid track has no instrument yet, so the whole gesture is refused and nothing changes.
        const auto steps = session.undoDescription();
        view.mouseUp(UI::event(view, centre(chr[0]), mods));
        require(session.undoDescription() == steps && on(violins).size() == 3 && on(cello).size() == 2, "D79 UI: a refused glue changes nothing");

        // Work still posted by the fixture and its edits (Tracktion's name tidy-up, clip timers) writes into the undo
        // history. The running app delivers it at once; unless the test does, a slow machine files it as a step of its own.
        const auto settle = [] { UI::pump(1500); };
        settle();
        // Glue Parts on the two cello parts: rendered through the bar, one audio part, one undo step.
        require(session.selectParts(cel) && main.commands.enabled(command::glueParts) && main.commands.invoke(command::glueParts),
                "D79 UI: Glue Parts on the cello parts");
        // The render is posted and takes as long as the machine needs.
        for (int i = 0; i < 200 && (i == 0 || main.glueRendering || on(cello).size() != 1); ++i) UI::pump(50);
        require(on(cello).size() == 1 && session.isAudioPart(on(cello).front()) && session.undoDescription() == "Glue" && !main.glueRendering,
                "D79 UI: the cello parts are one audio part");
        require(session.undo() && on(cello).size() == 2, "D79 UI: undo");

        // The hybrid question, with an instrument in the Plugin slot.
        require(session.selectTrack(index(harpTrack)) && session.loadInstrument(harp).wasOk(), "D79 UI: Harp instrument");
        settle();
        require(session.selectParts(hrp) && main.commands.invoke(command::glueParts) && main.glueQuestion != nullptr
                && main.glueQuestion->content().heading == "Glue Harp to audio?" && main.glueQuestion->content().primary == juce::String::fromUTF8("Glue to Audio ↩"),
                "D79 UI: MIDI with audio asks first");
        if (renders != juce::File()) UI::write(main.glueQuestion->createComponentSnapshot(main.glueQuestion->box()), renders.getChildFile("glue-question.png"));
        main.glueQuestion->secondaryButton().triggerClick(); // asynchronous, and the box closes on a later message
        for (int i = 0; i < 100 && main.glueQuestion != nullptr; ++i) UI::pump(20);
        require(main.glueQuestion == nullptr && on(harpTrack).size() == 2, "D79 UI: Cancel leaves the parts");
        require(session.selectParts(hrp) && main.commands.invoke(command::glueParts) && main.glueQuestion != nullptr, "D79 UI: ask again");
        main.glueQuestion->primaryButton().triggerClick();
        for (int i = 0; i < 100 && (main.glueQuestion != nullptr || on(harpTrack).size() != 1); ++i) UI::pump(20);
        require(on(harpTrack).size() == 1 && session.isAudioPart(on(harpTrack).front()) && session.undoDescription() == "Glue",
                ("D79 UI: Glue to Audio makes one audio part: parts " + juce::String(static_cast<int>(on(harpTrack).size()))
                 + ", undo '" + session.undoDescription() + "'").toRawUTF8());
        engine.getPluginManager().createPluginInstance = {};
        std::cout << "D79 glue in the window PASS\n";
    }
};
}
