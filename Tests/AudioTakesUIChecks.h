#pragma once
#include "AudioEditingUIChecks.h"

namespace composer
{
// D76 in the real window: an audio part with three takes linked across two tracks, its take lanes (waveforms,
// Solo take, take gain, link glyph), the comp drawn on the part with each cut's crossfade, a Select comp drag, a
// Cmd slip on a lane, a cut crossfade dragged at high zoom, the shape commands on the pointed cut, the refusal
// notice with Flatten Comp, and the real-component snapshots compared with the approved D76 boards.
struct AudioTakesUIChecks
{
    using UI = AudioEditingUIChecks;
    static juce::ModifierKeys mods(int flags) { return juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | flags); }
    static juce::MouseEvent event(juce::Component& target, juce::Point<float> point, juce::ModifierKeys keys = juce::ModifierKeys::leftButtonModifier)
    { return UI::event(target, point, keys); }
    static void render(juce::Component& component, const juce::File& renders, const juce::String& name)
    {
        if (renders == juce::File()) return;
        renders.createDirectory();
        auto file = renders.getChildFile(name);
        file.deleteFile();
        juce::FileOutputStream stream(file);
        juce::PNGImageFormat().writeImageToStream(component.createComponentSnapshot(component.getLocalBounds(), true, 1.0f), stream);
    }

    static void run(const juce::File& directory, const juce::File& renders)
    {
        namespace at = audioTakes;
        style::LookAndFeel look;
        juce::LookAndFeel::setDefaultLookAndFeel(&look);
        juce::Typeface::clearTypefaceCache();
        struct Reset { ~Reset() { juce::LookAndFeel::setDefaultLookAndFeel(nullptr); } } reset;
        const auto sources = directory.getChildFile("TakeSources");
        sources.createDirectory();
        const auto wave = [&](const juce::String& name, float level) { return AudioEditingChecks::writeWave(sources.getChildFile(name), 48000, 1, 9.0, level); };
        const juce::File files[] { wave("Vln I Close 1.wav", 0.55f), wave("Vln I Close 2.wav", 0.8f), wave("Vln I Close 3.wav", 0.35f),
                                   wave("Vln I Room 1.wav", 0.4f), wave("Vln I Room 2.wav", 0.6f), wave("Vln I Room 3.wav", 0.3f) };

        MainComponent main(directory.getChildFile("AudioTakesUI"));
        main.setSize(1400, 900);
        auto& session = main.session;
        require(session.newComposition().wasOk(), "D76 UI fixture");
        const auto add = [&](const juce::String& name, juce::Colour colour)
        {
            require(session.addAudioTrack().wasOk() && session.renameTrack(session.selectedTrackIdentity(), name).wasOk()
                    && session.setTrackColour(session.selectedTrackIdentity(), colour).wasOk(), "D76 UI: a track");
            return session.selectedTrackIdentity();
        };
        const auto close = add("Vln I Close", juce::Colour(0xff4a6ba8));
        const auto room = add("Vln I Room", juce::Colour(0xff6e9ab8));
        const auto spare = add("Spare", juce::Colour(0xff8f8a34));
        // Every file imported once (on the spare track for the later takes), so each is a package reference.
        main.importAudioFiles({ files[0] }, close, 0);
        UI::settle(main);
        main.importAudioFiles({ files[3] }, room, 0);
        UI::settle(main);
        std::vector<juce::String> references;
        for (const int i : { 1, 2, 4, 5 })
        {
            main.importAudioFiles({ files[i] }, spare, 0);
            UI::settle(main);
            const auto part = UI::audioOn(session, spare).back().identity;
            references.push_back(part[tracktion::IDs::source].toString());
            require(session.deletePart(part).wasOk(), "D76 UI: only the reference is needed");
        }
        // The takes as three passes of one New take recording leave them: take 3 on 0-2 s, take 1 on 2-5 s, take 2 after.
        auto& history = session.edit->getUndoManager();
        history.beginNewTransaction("Record");
        const auto group = juce::Uuid().toString();
        for (const auto& [track, refs] : { std::pair { close, std::vector { references[0], references[1] } }, std::pair { room, std::vector { references[2], references[3] } } })
        {
            auto* host = session.makeAudioHost(*session.findAudioPart(UI::audioOn(session, track).front().identity));
            auto state = at::read(host->state);
            const auto region = state.takes.front().regions.front();
            for (const auto& ref : refs) { auto r = region; r.source = ref; r.gainDb = 0; state.takes.push_back({ { r }, 0 }); }
            state.comp = at::with(at::with({ { at::origin, 2 } }, 2.0, 5.0, 0), 5.0, 9.0, 1);
            at::write(host->state, state, &history);
            host->state.setProperty(at::groupID, group, &history);
        }
        session.reconcileAudioTakes(&history);
        const auto closePart = UI::audioOn(session, close).front().identity, roomPart = UI::audioOn(session, room).front().identity;
        require(session.isAudioTakePart(closePart) && session.partTakeCount(closePart) == 3 && session.takeGroupSize(closePart) == 2, "D76 UI: three linked takes");
        require(UI::audioOn(session, close).size() == 1, "D76 UI: the segments are no parts of their own");
        require(session.setTrackHeights({ { close, 76 }, { room, 56 } }).wasOk(), "D76 UI: heights");
        require(session.setTakeGain(close, 1, -1.5).wasOk(), "D76 UI: Take 2 at -1.5 dB");
        session.setTakeLanesShown(close, true);
        auto zoom = session.viewZoom();
        zoom.arrangementPixelsPerBeat = 87.0 / 4.0 * 2.0 * (60.0 / 72.0); // about the board's scale
        session.setViewZoom(zoom);
        main.refresh();
        auto& arrangement = main.arrangement;
        arrangement.refresh();
        auto& timeline = arrangement.timelineView();
        auto rows = arrangement.takeLaneRows();
        require(rows.size() == 3, "D76 UI: one lane per take");
        auto* header = arrangement.takeLaneHeader(close, 1);
        require(header != nullptr, "D76 UI: the lane header");
        juce::Slider* gain = nullptr;
        juce::Button* solo = nullptr;
        for (auto* child : header->getChildren())
        {
            if (auto* slider = dynamic_cast<juce::Slider*>(child)) gain = slider;
            else if (auto* button = dynamic_cast<juce::Button*>(child); button && button->getTitle().contains("solo")) solo = button;
        }
        require(gain && solo && gain->isVisible() && solo->isVisible() && std::abs(gain->getValue() + 1.5) < 1.0e-9,
                "D76 UI: an audio lane shows Solo take and its gain");
        // The waveforms come from Tracktion's thumbnails, read off the message thread: paint them once they are in.
        arrangement.createComponentSnapshot(arrangement.getLocalBounds());
        for (int i = 0; i < 60; ++i) UI::pump(25);
        arrangement.refresh();
        render(arrangement, renders, "arrangement-audio-takes.png");

        // Solo take from its S, then off.
        solo->triggerClick();
        juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
        require(session.soloTake(close) == 1 && session.takeRanges(closePart, 1).size() == 1, "D76 UI: S solos the take");
        arrangement.refresh();
        render(arrangement, renders, "arrangement-solo-take.png");
        solo->triggerClick();
        juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
        require(!session.soloTake(close), "D76 UI: S again returns to the comp");

        // The gain slider writes one undo step when it is set without a drag.
        gain->setValue(3.0, juce::sendNotificationSync);
        require(std::abs(session.takeGain(close, 1) - 3.0) < 1.0e-9 && history.getUndoDescription() == "Take gain", "D76 UI: the gain slider sets the take gain");
        require(session.undo() && std::abs(session.takeGain(close, 1) + 1.5) < 1.0e-9, "D76 UI: undo the gain");
        arrangement.refresh();

        // A Select drag on Take 2's lane comps that range (the group follows).
        arrangement.setTool(Arrangement::Tool::select);
        rows = arrangement.takeLaneRows();
        const auto beat = [&](double seconds) { return session.beatAtSeconds(seconds); };
        timeline.mouseDown(event(timeline, arrangement.takeLanePoint(rows[1], beat(0.5))));
        timeline.mouseDrag(event(timeline, arrangement.takeLanePoint(rows[1], beat(1.5))));
        render(arrangement, renders, "arrangement-audio-comp-drag.png");
        timeline.mouseUp(event(timeline, arrangement.takeLanePoint(rows[1], beat(1.5))));
        require(session.takeRanges(closePart, 1).size() == 2 && session.takeRanges(roomPart, 1).size() == 2, "D76 UI: the drag comps both linked parts");
        require(session.undo(), "D76 UI: undo the comp drag");
        arrangement.refresh();

        // Cmd-drag on Take 1's lane slips its audio.
        rows = arrangement.takeLaneRows();
        const auto slipFrom = arrangement.takeLanePoint(rows[0], beat(3.0)), slipTo = slipFrom + juce::Point<float>(-30.0f, 0.0f);
        timeline.mouseDown(event(timeline, slipFrom, mods(juce::ModifierKeys::commandModifier)));
        timeline.mouseDrag(event(timeline, slipTo, mods(juce::ModifierKeys::commandModifier)));
        render(arrangement, renders, "lane-slip.png");
        timeline.mouseUp(event(timeline, slipTo, mods(juce::ModifierKeys::commandModifier)));
        require(session.takeSlip(closePart, 0) < -0.05 && history.getUndoDescription() == "Slip take", "D76 UI: Cmd-drag slips the take, snapped");
        require(session.undo() && session.takeSlip(closePart, 0) == 0, "D76 UI: undo the slip");
        arrangement.refresh();

        // At high zoom a cut's crossfade shows D70's drawing; its edge drags this cut's length.
        require(session.setCompCrossfade(closePart, session.compCrossfades(closePart)[0].beat, 0.05).wasOk(), "D76 UI: a 50 ms crossfade");
        zoom.arrangementPixelsPerBeat = 2400;
        session.setViewZoom(zoom);
        main.refresh();
        arrangement.revealPlayhead(beat(2.0));
        arrangement.refresh();
        auto cut = session.compCrossfades(closePart)[0];
        PartInfo info;
        for (const auto& p : session.parts()) if (p.identity == closePart) info = p;
        auto rect = arrangement.partBounds(info);
        const float edge = arrangement.takeLanePoint(arrangement.takeLaneRows()[0], beat(session.secondsAtBeat(cut.beat) + 0.025)).x;
        const juce::Point<float> edgePoint { edge, rect.getY() + 30.0f };
        timeline.mouseMove(event(timeline, edgePoint, juce::ModifierKeys()));
        require(timeline.getMouseCursor() == juce::MouseCursor::LeftRightResizeCursor && arrangement.focusedCompCut(), "D76 UI: a crossfade edge shows the resize cursor");
        timeline.mouseDown(event(timeline, edgePoint));
        const float wider = arrangement.takeLanePoint(arrangement.takeLaneRows()[0], beat(session.secondsAtBeat(cut.beat) + 0.06)).x;
        timeline.mouseDrag(event(timeline, { wider, edgePoint.y }));
        render(arrangement, renders, "cut-crossfade-drag.png");
        timeline.mouseUp(event(timeline, { wider, edgePoint.y }));
        cut = session.compCrossfades(closePart)[0];
        require(std::abs(cut.seconds - 0.12) < 0.002 && history.getUndoDescription() == "Comp crossfade", ("D76 UI: dragging the edge sets the cut's own length: " + juce::String(cut.seconds)).toRawUTF8());
        // The shape commands act on the pointed cut.
        main.commands.invoke(command::compCrossfadeEqualGain);
        require(session.compCrossfades(closePart)[0].equalGain, "D76 UI: Comp Crossfade Shape: Equal Gain on the pointed cut");

        // Flatten from the command, then Undo from the command: the takes come back.
        session.selectPart(closePart);
        main.refresh();
        main.commands.invoke(command::takeFlatten);
        require(UI::audioOn(session, close).size() == 3 && history.getUndoDescription() == "Flatten comp" && main.commands.enabled(command::undo),
                "D76 UI: Flatten comp is one undo step");
        main.commands.invoke(command::undo);
        require(UI::audioOn(session, close).size() == 1 && session.isAudioTakePart(UI::audioOn(session, close).front().identity), "D76 UI: Undo after Flatten comp brings the takes back");
        // The part's Takes submenu, then Cmd+Z on the timeline.
        main.refresh();
        arrangement.performPartAction(Arrangement::takeActionFlatten, UI::audioOn(session, close).front().identity, close, 0);
        require(UI::audioOn(session, close).size() == 3, "D76 UI: the part menu's Flatten comp");
        arrangement.focusTimeline();
        const bool handled = main.commands.manager.getKeyMappings()->keyPressed(juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0), &timeline);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
        require(handled && UI::audioOn(session, close).size() == 1 && session.isAudioTakePart(UI::audioOn(session, close).front().identity),
                "D76 UI: Cmd+Z after the menu's Flatten comp brings the takes back");
        // Processing a part with takes is refused with the Flatten notice.
        session.selectPart(closePart);
        main.refresh();
        require(main.showResult(session.reverseAudioParts({ closePart })) == false && main.takesNotice != nullptr,
                "D76 UI: the refusal shows the notice with Flatten Comp");
        render(*main.takesNotice, renders, "flatten-notice.png");
        main.takesNotice.reset();
        require(main.commands.shortcut(command::takeSolo).isEmpty() && main.commands.find(command::takeSolo) != nullptr, "D76 UI: Solo Take is a registry command, unassigned");
        // After save and reopen: the menu's Flatten comp, then Cmd+Z, shows the part with takes again.
        {
            const auto document = directory.getChildFile("Takes.composer");
            require(session.save(document).wasOk() && session.open(document).wasOk(), "D76 UI: save and reopen");
            main.refresh();
            const auto reopened = session.trackIdentity(1);
            const auto host = UI::audioOn(session, reopened).front().identity;
            require(session.isAudioTakePart(host), "D76 UI: reopened with its takes");
            arrangement.performPartAction(Arrangement::takeActionFlatten, host, reopened, 0);
            const auto flatDescription = session.edit->getUndoManager().getUndoDescription();
            const auto flatParts = UI::audioOn(session, reopened).size();
            arrangement.focusTimeline();
            main.commands.manager.getKeyMappings()->keyPressed(juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0), &timeline);
            juce::MessageManager::getInstance()->runDispatchLoopUntil(50);
            const auto back = UI::audioOn(session, reopened);
            require(flatDescription == "Flatten comp" && flatParts == 3 && back.size() == 1 && session.isAudioTakePart(back.front().identity),
                    "D76 UI: after reopening, Cmd+Z undoes the menu's Flatten comp");
        }
        juce::ignoreUnused(spare);
    }
};
}
