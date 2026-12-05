#pragma once
#include "AudioFadeUIChecks.h"

namespace composer
{
// D71 in the real window: Control over an edge band (the stretch cursor's target and the lifted band), Control-
// click without moving (no stretch, and since D112 no menu), a MIDI right-edge stretch on the grid and with Alt, Escape, an
// audio left-edge stretch (free, Cmd on the grid) with its readout, the 400 % limit, a multi-selection, the ratio
// badge and the preparing bar, Reset Stretch in the part menu, Commands search and a live binding; and the
// real-component snapshots compared with the approved D71 boards.
struct StretchUIChecks
{
    using UI = AudioEditingUIChecks;
    static juce::ModifierKeys mods(int flags) { return juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | flags); }
    static constexpr int ctrl = juce::ModifierKeys::ctrlModifier;

    static void run(const juce::File& directory, const juce::File& renders)
    {
        const auto sources = directory.getChildFile("StretchSources");
        sources.createDirectory();
        const auto temp = AudioEditingChecks::writeWave(sources.getChildFile("Temp mix v3.wav"), 48000, 2, 12.0, 0.6f);
        const auto cello3 = AudioEditingChecks::writeWave(sources.getChildFile("Cello take 3.wav"), 48000, 1, 9.0, 0.7f);
        const auto cello4 = AudioEditingChecks::writeWave(sources.getChildFile("Cello take 4.wav"), 48000, 1, 9.0, 0.6f);
        const auto room = AudioEditingChecks::writeWave(sources.getChildFile("Room take 2.wav"), 48000, 2, 8.0, 0.4f);

        MainComponent main(directory.getChildFile("StretchUI"));
        main.setSize(1400, 900);
        auto& session = main.session;
        require(session.newComposition().wasOk(), "D71 UI fixture");
        const auto add = [&](bool audio, const juce::String& name, juce::Colour colour)
        {
            require((audio ? session.addAudioTrack() : session.addTrack()).wasOk() && session.renameTrack(session.selectedTrackIdentity(), name).wasOk()
                    && session.setTrackColour(session.selectedTrackIdentity(), colour).wasOk(), "D71 UI: a track");
            return session.selectedTrackIdentity();
        };
        const auto violins = add(false, "Violins I", juce::Colour(0xff2e7d6e));
        const auto horns = add(false, "Horns", juce::Colour(0xffa8703a));
        const auto tempTrack = add(true, juce::String::fromUTF8("Temp — Scene 12"), juce::Colour(0xff4a6ba8));
        const auto celloTrack = add(true, "Solo cello", juce::Colour(0xff5e8f62));
        const auto roomTrack = add(true, "Room take", juce::Colour(0xff6e9ab8));
        const auto big = trackHeight::presets[3];
        require(session.setTrackHeights({ { violins, big }, { horns, big }, { tempTrack, big }, { celloTrack, big }, { roomTrack, big } }).wasOk(), "D71 UI: Big rows");
        const auto midiPart = [&](const juce::ValueTree& track, double start, const std::vector<NoteValue>& notes)
        {
            require(session.addPart(UI::indexOf(session, track), start, 8).wasOk(), "D71 UI: a MIDI part");
            juce::ValueTree identity;
            for (const auto& p : session.parts()) if (!p.audio && session.trackIdentity(p.track) == track && std::abs(p.start - start) < 1.0e-9) identity = p.identity;
            std::vector<juce::ValueTree> added;
            require(session.setActivePart(identity) && session.addNotes(notes, added).wasOk(), "D71 UI: its notes");
            return identity;
        };
        const auto violinPart = midiPart(violins, 16, { { 0, 1.3, 64, 80 }, { 1.5, 0.8, 66, 80 }, { 2.5, 1.8, 68, 80 }, { 4.5, 1, 65, 80 }, { 5.5, 1.8, 62, 80 } });
        const auto hornPart = midiPart(horns, 4, { { 0.3, 1, 60, 80 }, { 1.4, 1, 62, 80 }, { 2.6, 1.3, 65, 80 }, { 4, 0.6, 63, 80 }, { 4.9, 2, 59, 80 }, { 7, 0.7, 57, 80 } });
        main.importAudioFiles({ temp }, tempTrack, 16);
        UI::settle(main);
        main.importAudioFiles({ cello3 }, celloTrack, 2);
        UI::settle(main);
        main.importAudioFiles({ cello4 }, celloTrack, 21);
        UI::settle(main);
        main.importAudioFiles({ room }, roomTrack, 4);
        UI::settle(main);
        const auto scale = static_cast<float>(main.arrangement.timelineScale());
        const auto secondsPx = static_cast<float>(scale * session.beatAtSeconds(1.0));
        auto& timeline = main.arrangement.timelineView();
        const auto partInfo = [&](const juce::ValueTree& identity)
        {
            for (const auto& p : session.parts()) if (p.identity == identity) return p;
            require(false, "D71 UI: the part exists");
            return PartInfo();
        };
        const auto rectOf = [&](const juce::ValueTree& identity) { return main.arrangement.partBounds(partInfo(identity)); };
        const auto tempPart = UI::audioOn(session, tempTrack).front().identity;
        const auto celloParts = UI::audioOn(session, celloTrack);
        const auto roomPart = UI::audioOn(session, roomTrack).front().identity;
        require(session.resizePart(tempPart, session.beatAtSeconds(6.0)).wasOk() && session.resizePart(celloParts[0].identity, session.beatAtSeconds(4.0)).wasOk()
                && session.resizePart(celloParts[1].identity, session.beatAtSeconds(4.0)).wasOk() && session.resizePart(roomPart, session.beatAtSeconds(3.0)).wasOk()
                && session.setAudioFade(tempPart, true, 0.6).wasOk() && session.setAudioFade(tempPart, false, 0.4).wasOk(), "D71 UI: part lengths and fades");
        main.refresh();

        // ---- Control over the edge band: the stretch target; the top corners stay fade handles ----
        auto violinRect = rectOf(violinPart);
        const juce::Point<float> violinEnd { violinRect.getRight() - 2.0f, violinRect.getCentreY() };
        require(main.arrangement.stretchEdgeAt(violinEnd) == std::optional<bool>(false)
                && main.arrangement.stretchEdgeAt({ violinRect.getX() + 2.0f, violinRect.getCentreY() }) == std::optional<bool>(true)
                && !main.arrangement.stretchEdgeAt(violinRect.getCentre()), "D71 UI: both edges of a MIDI part are stretch targets, its middle is not");
        const auto roomRect0 = rectOf(roomPart);
        const juce::Point<float> roomCorner { roomRect0.getRight() - 3.0f, roomRect0.getY() + 4.0f };
        require(!main.arrangement.stretchEdgeAt(roomCorner) && main.arrangement.fadeHandleAt(roomCorner)
                && main.arrangement.stretchEdgeAt({ roomRect0.getRight() - 2.0f, roomRect0.getCentreY() }), "D71 UI: an audio part's fade handle keeps its corner");
        timeline.mouseMove(UI::event(timeline, violinEnd, juce::ModifierKeys(ctrl)));
        require(main.arrangement.stretchHoverShown(), "D71 UI: Control over the band lifts it");
        if (renders != juce::File())
        {
            renders.createDirectory();
            UI::write(main.arrangement.createComponentSnapshot(UI::rowsArea(main, { violins }).expanded(0, 4)), renders.getChildFile("stretch-hover.png"));
        }
        timeline.mouseMove(UI::event(timeline, violinEnd, {}));
        require(!main.arrangement.stretchHoverShown(), "D71 UI: without Control the band is a plain resize again");

        // ---- Control-click without moving: no menu (D112), nothing stretched ----
        timeline.mouseDown(UI::event(timeline, violinEnd, mods(ctrl)));
        timeline.mouseUp(UI::event(timeline, violinEnd, juce::ModifierKeys(ctrl)));
        require(std::abs(partInfo(violinPart).length - 8) < 1.0e-9 && !juce::PopupMenu::dismissAllActiveMenus(),
                "D71 UI: Control-click without a drag stretches nothing and opens no menu (D112)");

        // ---- MIDI right edge: snapped to the grid, the readout, one undo step ----
        auto hornRect = rectOf(hornPart);
        const juce::Point<float> hornEnd { hornRect.getRight() - 2.0f, hornRect.getCentreY() };
        timeline.mouseDown(UI::event(timeline, hornEnd, mods(ctrl)));
        timeline.mouseDrag(UI::event(timeline, hornEnd.translated(2.04f * scale, 0), mods(ctrl)));
        require(main.arrangement.stretchPreview() && std::abs(*main.arrangement.stretchPreview() - 1.25) < 1.0e-6,
                ("D71 UI: the drag snaps the end to bar 4.3, 125 %: " + main.arrangement.stretchReadout()).toRawUTF8());
        require(main.arrangement.stretchReadout() == juce::String::fromUTF8("Stretch 125 % · 2.2.000 · grid"),
                ("D71 UI: the MIDI readout: " + main.arrangement.stretchReadout()).toRawUTF8());
        require(std::abs(main.arrangement.stretchedBounds(partInfo(hornPart)).getWidth() - 10 * scale) < 1.0f, "D71 UI: the preview is ten beats wide");
        if (renders != juce::File())
            UI::write(main.arrangement.createComponentSnapshot(UI::rowsArea(main, { violins, horns }).expanded(0, 4)), renders.getChildFile("stretch-midi.png"));
        timeline.mouseUp(UI::event(timeline, hornEnd.translated(2.04f * scale, 0), {}));
        require(std::abs(partInfo(hornPart).length - 10) < 1.0e-9 && std::abs(session.notes(hornPart).back().value.start - 7 * 1.25) < 1.0e-6,
                "D71 UI: the release stretches the part and its notes");
        require(session.undo() && std::abs(partInfo(hornPart).length - 8) < 1.0e-9 && session.redo(), "D71 UI: the stretch is one undo step");
        require(session.undo(), "D71 UI: back to eight beats");
        main.refresh();

        // ---- Alt frees it; Escape cancels ----
        hornRect = rectOf(hornPart);
        timeline.mouseDown(UI::event(timeline, hornEnd, mods(ctrl)));
        timeline.mouseDrag(UI::event(timeline, hornEnd.translated(2.3f * scale, 0), mods(ctrl | juce::ModifierKeys::altModifier)));
        require(main.arrangement.stretchPreview() && std::abs(*main.arrangement.stretchPreview() - 10.3 / 8) < 2.0 / scale / 8
                && !main.arrangement.stretchReadout().contains("grid"), "D71 UI: with Alt the end moves freely");
        require(timeline.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)) && !main.arrangement.stretchPreview(), "D71 UI: Escape cancels");
        timeline.mouseUp(UI::event(timeline, hornEnd.translated(2.3f * scale, 0), {}));
        require(std::abs(partInfo(hornPart).length - 8) < 1.0e-9, "D71 UI: nothing changed");

        // ---- Audio left edge: free, the fades scale, the readout in seconds ----
        main.refresh();
        auto tempRect = rectOf(tempPart);
        const juce::Point<float> tempStart { tempRect.getX() + 2.0f, tempRect.getCentreY() };
        timeline.mouseDown(UI::event(timeline, tempStart, mods(ctrl)));
        timeline.mouseDrag(UI::event(timeline, tempStart.translated(-1.5f * secondsPx, 0), mods(ctrl)));
        require(main.arrangement.stretchPreview() && std::abs(*main.arrangement.stretchPreview() - 1.25) < 2.0 / secondsPx / 6,
                ("D71 UI: the audio stretch follows the pointer: " + main.arrangement.stretchReadout()).toRawUTF8());
        require(main.arrangement.stretchReadout().startsWith("Stretch 125 %") && main.arrangement.stretchReadout().endsWith(" s"),
                ("D71 UI: the audio readout: " + main.arrangement.stretchReadout()).toRawUTF8());
        if (renders != juce::File())
        {
            UI::loadWaveforms(main);
            UI::write(main.arrangement.createComponentSnapshot(UI::rowsArea(main, { horns, tempTrack }).expanded(0, 4)), renders.getChildFile("stretch-audio.png"));
        }
        timeline.mouseUp(UI::event(timeline, tempStart.translated(-1.5f * secondsPx, 0), {}));
        {
            const auto v = *session.audioPart(tempPart);
            require(std::abs(v.stretch - 1.25) < 1.0e-3 && std::abs(v.fadeInSeconds - 0.75) < 1.0e-3 && std::abs(v.startSeconds + v.lengthSeconds - (session.secondsAtBeat(16) + 6.0)) < 1.0e-6,
                    "D71 UI: the release stretches the audio part, end fixed, fades scaled");
        }
        // Cmd snaps the audio edge to the grid.
        main.refresh();
        tempRect = rectOf(tempPart);
        timeline.mouseDown(UI::event(timeline, { tempRect.getRight() - 2.0f, tempRect.getCentreY() }, mods(ctrl)));
        timeline.mouseDrag(UI::event(timeline, { tempRect.getRight() + 0.37f * scale, tempRect.getCentreY() }, mods(ctrl | juce::ModifierKeys::commandModifier)));
        require(main.arrangement.stretchReadout().endsWith("grid"), ("D71 UI: Cmd snaps an audio edge: " + main.arrangement.stretchReadout()).toRawUTF8());
        require(timeline.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)), "D71 UI: Escape");
        timeline.mouseUp(UI::event(timeline, tempRect.getCentre(), {}));

        // ---- The limit: an audio part at 200 % stops at 400 % ----
        require(session.stretchParts({ roomPart }, 2.0, false).wasOk(), "D71 UI: the room take at 200 %");
        main.refresh();
        const auto roomRect = rectOf(roomPart);
        const juce::Point<float> roomEnd { roomRect.getRight() - 2.0f, roomRect.getCentreY() };
        timeline.mouseDown(UI::event(timeline, roomEnd, mods(ctrl)));
        timeline.mouseDrag(UI::event(timeline, roomEnd.translated(roomRect.getWidth() * 1.4f, 0), mods(ctrl)));
        require(main.arrangement.stretchPreview() && std::abs(*main.arrangement.stretchPreview() - 2.0) < 1.0e-9
                && main.arrangement.stretchReadout().startsWith(juce::String::fromUTF8("Stretch 400 % · limit")),
                ("D71 UI: the drag stops at 400 % in total: " + main.arrangement.stretchReadout()).toRawUTF8());
        timeline.mouseUp(UI::event(timeline, roomEnd.translated(roomRect.getWidth() * 1.4f, 0), {}));
        require(std::abs(session.audioPart(roomPart)->stretch - 4.0) < 1.0e-6, "D71 UI: the room take at 400 %");

        // ---- The badge and the preparing bar ----
        require(session.stretchParts({ celloParts[0].identity }, 1.25, false).wasOk(), "D71 UI: cello take 3 at 125 %");
        StretchChecks::waitPrepared(session, celloParts[0].identity);
        require(session.stretchParts({ celloParts[1].identity }, 0.8, false).wasOk() && session.audioPart(celloParts[1].identity)->warpPending,
                "D71 UI: cello take 4 at 80 % is being prepared");
        main.refresh();
        if (renders != juce::File())
        {
            UI::loadWaveforms(main);
            UI::write(main.arrangement.createComponentSnapshot(UI::rowsArea(main, { tempTrack, celloTrack, roomTrack }).expanded(0, 4)), renders.getChildFile("stretch-badge.png"));
        }

        // ---- A multi-selection stretches by one ratio, each part from its own start ----
        require(session.selectParts({ violinPart, hornPart }, hornPart), "D71 UI: both MIDI parts selected");
        main.refresh();
        hornRect = rectOf(hornPart);
        timeline.mouseDown(UI::event(timeline, { hornRect.getRight() - 2.0f, hornRect.getCentreY() }, mods(ctrl)));
        timeline.mouseDrag(UI::event(timeline, { hornRect.getRight() - 2.0f - 4.0f * scale, hornRect.getCentreY() }, mods(ctrl)));
        timeline.mouseUp(UI::event(timeline, { hornRect.getRight() - 2.0f - 4.0f * scale, hornRect.getCentreY() }, {}));
        require(std::abs(partInfo(hornPart).length - 4) < 1.0e-9 && std::abs(partInfo(violinPart).length - 4) < 1.0e-9
                && std::abs(partInfo(violinPart).start - 16) < 1.0e-9, "D71 UI: both halve, each keeping its start");
        require(session.undo() && std::abs(partInfo(violinPart).length - 8) < 1.0e-9 && std::abs(partInfo(hornPart).length - 8) < 1.0e-9,
                "D71 UI: one undo step for the selection");

        // ---- Reset Stretch: the part menu, the registry, Commands search and a live binding ----
        require(session.selectPart(celloParts[0].identity), "D71 UI: select cello take 3");
        {
            bool listed = false;
            const auto menu = main.arrangement.partMenu(celloParts[0].identity);
            for (juce::PopupMenu::MenuItemIterator it(menu); it.next();)
                if (it.getItem().text == "Reset Stretch") listed = it.getItem().itemID == command::resetStretch && it.getItem().isEnabled;
            require(listed, "D71 UI: the audio part menu lists Reset Stretch, enabled on a stretched part");
        }
        const auto found = main.commands.search("stretch");
        require(std::find(found.begin(), found.end(), command::resetStretch) != found.end(), "D71 UI: Commands search finds Reset Stretch");
        require(main.commands.shortcut(command::resetStretch).isEmpty(), "D71 UI: unbound by default");
        const juce::KeyPress key('r', juce::ModifierKeys::ctrlModifier | juce::ModifierKeys::altModifier, 0);
        main.commands.manager.getKeyMappings()->addKeyPress(command::resetStretch, key);
        {
            juce::String shown;
            const auto menu = main.arrangement.partMenu(celloParts[0].identity);
            for (juce::PopupMenu::MenuItemIterator it(menu); it.next();)
                if (it.getItem().text == "Reset Stretch") shown = it.getItem().shortcutKeyDescription;
            require(shown.isNotEmpty() && shown == main.commands.shortcut(command::resetStretch), "D71 UI: the menu shows the live binding");
        }
        require(main.commands.enabled(command::resetStretch) && main.commands.invoke(command::resetStretch)
                && std::abs(session.audioPart(celloParts[0].identity)->stretch - 1.0) < 1.0e-9, "D71 UI: Reset Stretch through the registry");
        require(!main.commands.enabled(command::resetStretch), "D71 UI: nothing left to reset");
        std::cout << "PASS: D71 part-edge time stretch (window)\n";
    }
};
}
