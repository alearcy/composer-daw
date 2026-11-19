#pragma once
#include "AudioProcessUIChecks.h"

namespace composer
{
// D77 in the real window: the three commands (registry, Commands search, unbound, availability), the audio part menu's
// rows with live bindings, Show Gain Lines from the registry and the tool row, a point drawn and dragged on the line
// (one undo step each), the flat line's drag changing the part gain, the Part Gain call-out moving two parts by the
// same amount, Reset Gain Curve, the audio editor's line, and the real-component snapshots compared with the board.
struct GainCurveUIChecks
{
    using UI = AudioEditingUIChecks;
    static juce::ModifierKeys mods(int extra) { return juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | extra); }
    // The gain line's band on a part (previewBounds) and the y of a level on it.
    static juce::Rectangle<float> band(juce::Rectangle<float> rect)
    {
        const auto offset = std::min(17.0f, rect.getHeight() - 3);
        return { rect.getX(), rect.getY() + offset, rect.getWidth(), std::max(1.0f, rect.getHeight() - offset - 4) };
    }
    static float yOf(juce::Rectangle<float> rect, double db)
    {
        const auto b = band(rect);
        return b.getBottom() - static_cast<float>(gainCurve::positionOf(db)) * b.getHeight();
    }

    static void run(const juce::File& directory, const juce::File& renders)
    {
        const auto sources = directory.getChildFile("GainUISources");
        sources.createDirectory();
        const auto cello = AudioEditingChecks::writeWave(sources.getChildFile("Cello take 3.wav"), 48000, 1, 9.0, 0.45f);
        const auto celloB = AudioEditingChecks::writeWave(sources.getChildFile("Cello take 4.wav"), 48000, 1, 6.0, 0.4f);
        const auto temp = AudioEditingChecks::writeWave(sources.getChildFile("Temp cue 1M2.wav"), 48000, 2, 14.0, 0.6f);
        const auto pad = AudioEditingChecks::writeWave(sources.getChildFile("Low strings pad.wav"), 48000, 2, 8.0, 0.5f);

        MainComponent main(directory.getChildFile("GainUI"));
        main.setSize(1400, 900);
        auto& session = main.session;
        require(session.newComposition().wasOk(), "D77 UI fixture");
        const auto add = [&](const juce::String& name, juce::Colour colour)
        {
            require(session.addAudioTrack().wasOk() && session.renameTrack(session.selectedTrackIdentity(), name).wasOk()
                    && session.setTrackColour(session.selectedTrackIdentity(), colour).wasOk(), "D77 UI: a track");
            return session.selectedTrackIdentity();
        };
        const auto celloTrack = add("Solo Cello", juce::Colour(0xffa8703a));
        const auto tempTrack = add("Temp Score", juce::Colour(0xff4a6ba8));
        const auto padTrack = add("Strings Low", juce::Colour(0xff2e7d6e));
        const auto big = trackHeight::presets[3];
        require(session.setTrackHeights({ { celloTrack, big }, { tempTrack, big }, { padTrack, big } }).wasOk(), "D77 UI: Big rows");
        main.importAudioFiles({ cello }, celloTrack, 2);
        UI::settle(main);
        main.importAudioFiles({ celloB }, celloTrack, 22);
        UI::settle(main);
        main.importAudioFiles({ temp }, tempTrack, 0);
        UI::settle(main);
        main.importAudioFiles({ pad }, padTrack, 8);
        UI::settle(main);
        const auto cellos = UI::audioOn(session, celloTrack);
        const auto take3 = cellos[0].identity, take4 = cellos[1].identity;
        const auto tempPart = UI::audioOn(session, tempTrack).front().identity;
        const auto padPart = UI::audioOn(session, padTrack).front().identity;
        require(session.setAudioFade(tempPart, true, 1.0).wasOk(), "D77 UI: a fade in on the temp cue");
        auto& timeline = main.arrangement.timelineView();
        const auto rectOf = [&](const juce::ValueTree& identity)
        {
            for (const auto& p : session.parts()) if (p.identity == identity) return main.arrangement.partBounds(p);
            return juce::Rectangle<float>();
        };

        // ---- Commands: registry, Commands search, unbound, availability ----
        for (const auto& [query, id] : { std::pair { "gain lines", command::showGainLines }, std::pair { "part gain", command::partGain },
                                         std::pair { "gain curve", command::resetGainCurve } })
        {
            const auto found = main.commands.search(query);
            require(std::find(found.begin(), found.end(), id) != found.end() && main.commands.shortcut(id).isEmpty(),
                    (juce::String("D77 UI: Commands search finds ") + query + ", unbound").toRawUTF8());
        }
        require(session.selectPart(take3) && main.commands.enabled(command::partGain) && !main.commands.enabled(command::resetGainCurve),
                "D77 UI: Part Gain… available on an audio part; Reset Gain Curve needs points");

        // ---- The audio part menu: Part Gain… and Reset Gain Curve after Reset Part Gain, with live bindings ----
        main.commands.manager.getKeyMappings()->addKeyPress(command::partGain, juce::KeyPress('g', juce::ModifierKeys::commandModifier | juce::ModifierKeys::altModifier, 0));
        {
            std::vector<int> listed;
            juce::String key;
            const auto menu = main.arrangement.partMenu(take3);
            for (juce::PopupMenu::MenuItemIterator it(menu); it.next();)
            {
                const auto& item = it.getItem();
                if (item.itemID == command::resetPartGain || item.itemID == command::partGain || item.itemID == command::resetGainCurve
                    || item.itemID == command::stripSilence) listed.push_back(item.itemID);
                if (item.itemID == command::partGain) key = item.shortcutKeyDescription;
            }
            require(listed == std::vector<int> { command::resetPartGain, command::partGain, command::resetGainCurve, command::stripSilence },
                    "D77 UI: the part menu lists Part Gain… and Reset Gain Curve after Reset Part Gain");
            require(key.isNotEmpty() && key == main.commands.shortcut(command::partGain), "D77 UI: the part menu shows the live binding");
        }

        // ---- Show Gain Lines: the registry and the tool row's toggle ----
        require(!session.showGainLines() && main.commands.invoke(command::showGainLines) && session.showGainLines()
                && main.arrangement.gainLinesButton.getToggleState(), "D77 UI: Show Gain Lines from the registry lights the tool row");
        main.refresh();
        if (renders != juce::File())
        {
            renders.createDirectory();
            UI::write(main.arrangement.createComponentSnapshot({ 0, 0, main.arrangement.getWidth(), 28 }), renders.getChildFile("gain-tool-row.png"));
        }

        // ---- Draw a point with the Draw tool, then drag it with Select ----
        main.arrangement.performCommand(command::arrangementDraw);
        auto rect = rectOf(take3);
        const auto at = juce::Point<float> { rect.getX() + rect.getWidth() * 0.4f, yOf(rect, -6.0) };
        timeline.mouseDown(UI::event(timeline, at, mods(juce::ModifierKeys::altModifier)));
        timeline.mouseUp(UI::event(timeline, at, {}));
        auto points = session.gainCurvePoints(take3);
        require(points.size() == 1 && std::abs(points[0].db + 6.0) < 0.6, (juce::String("D77 UI: Draw adds a point on the line (") + juce::String(points.empty() ? 0.0 : points[0].db, 2) + " dB)").toRawUTF8());
        require(main.commands.enabled(command::resetGainCurve), "D77 UI: Reset Gain Curve is available with points");
        main.arrangement.performCommand(command::arrangementSelect);
        main.refresh();
        rect = rectOf(take3);
        const auto pointAt = juce::Point<float> { at.x, yOf(rect, points[0].db) };
        timeline.mouseDown(UI::event(timeline, pointAt, mods(juce::ModifierKeys::altModifier)));
        timeline.mouseDrag(UI::event(timeline, pointAt.translated(0, 30.0f), mods(juce::ModifierKeys::altModifier)));
        if (renders != juce::File())
        {
            renders.createDirectory();
            UI::loadWaveforms(main);
            UI::write(main.arrangement.createComponentSnapshot(UI::rowsArea(main, { celloTrack }).expanded(0, 4)), renders.getChildFile("gain-drag.png"));
        }
        timeline.mouseUp(UI::event(timeline, pointAt.translated(0, 30.0f), {}));
        points = session.gainCurvePoints(take3);
        require(points.size() == 1 && points[0].db < -9.0, (juce::String("D77 UI: dragging the point lowers it (") + juce::String(points[0].db, 2) + " dB)").toRawUTF8());
        {
            // Cmd+Z as the keyboard sends it, with the timeline focused: the point returns, on screen too.
            const auto undoKey = juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0);
            if (!timeline.keyPressed(undoKey)) main.commands.manager.getKeyMappings()->keyPressed(undoKey, &timeline);
            UI::pump(50);
            const auto back = session.gainCurvePoints(take3);
            require(back.size() == 1 && std::abs(back[0].db + 6.0) < 0.6, (juce::String("D77 UI: Cmd+Z returns the point (") + juce::String(back.empty() ? 0.0 : back[0].db, 2) + " dB)").toRawUTF8());
            const auto shown = session.gainLanePoints(take3);
            require(shown.size() == 1 && std::abs(gainCurve::dbOf(shown[0].value) - back[0].db) < 0.05, "D77 UI: the line shows the returned point");
        }

        // ---- The flat line of a part without points: its part gain ----
        main.refresh();
        auto flat = rectOf(take4);
        const auto onLine = juce::Point<float> { flat.getCentreX(), yOf(flat, 0.0) };
        timeline.mouseDown(UI::event(timeline, onLine, mods(0)));
        timeline.mouseDrag(UI::event(timeline, onLine.translated(0, -10.0f), mods(0)));
        timeline.mouseDrag(UI::event(timeline, onLine.translated(0, -20.0f), mods(0)));
        timeline.mouseUp(UI::event(timeline, onLine.translated(0, -20.0f), {}));
        const auto raised = session.partGainDb(take4);
        require(raised > 1.0 && session.gainCurvePoints(take4).empty(), (juce::String("D77 UI: dragging the flat line raises the part gain (") + juce::String(raised, 2) + " dB)").toRawUTF8());
        require(session.undo() && std::abs(session.partGainDb(take4)) < 1.0e-4, "D77 UI: the flat drag is one undo step");

        // ---- Part Gain…: two parts move by the same amount, live, one undo step per change ----
        require(session.setAudioPartGains({ { take3, 2.0 } }).wasOk() && session.setAudioPartGains({ { take4, -3.0 } }).wasOk(), "D77 UI: two part gains");
        require(session.selectParts({ take3, take4 }, take3) && main.commands.invoke(command::partGain) && main.arrangement.audioProcessOpen(),
                "D77 UI: Part Gain… opens its call-out");
        require(!main.commands.enabled(command::partGain), "D77 UI: unavailable while the call-out is open");
        auto* box = main.arrangement.processBox.getComponent();
        auto* view = box != nullptr ? dynamic_cast<PartGainView*>(box->getChildComponent(0)) : nullptr;
        require(view != nullptr && std::abs(view->slider().getValue() - 2.0) < 1.0e-6, "D77 UI: the slider shows the first part's gain");
        require(view->slider().getTextFromValue(-6.0) == juce::String::fromUTF8("−6.0 dB") && std::abs(view->slider().getValueFromText(juce::String::fromUTF8("−4.5 dB")) + 4.5) < 1.0e-9,
                "D77 UI: the slider reads and types dB");
        view->slider().setValue(4.5, juce::sendNotificationSync);
        require(std::abs(session.partGainDb(take3) - 4.5) < 1.0e-4 && std::abs(session.partGainDb(take4) + 0.5) < 1.0e-4, "D77 UI: both parts move by +2.5 dB");
        if (renders != juce::File()) UI::write(box->createComponentSnapshot(box->getLocalBounds()), renders.getChildFile("part-gain-callout.png"));
        view->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
        for (int i = 0; i < 100 && main.arrangement.audioProcessOpen(); ++i) UI::pump(10);
        require(session.undo() && std::abs(session.partGainDb(take3) - 2.0) < 1.0e-4 && std::abs(session.partGainDb(take4) + 3.0) < 1.0e-4,
                "D77 UI: the call-out's change is one undo step");

        // ---- The board's fixture: curves on the cello and the temp cue; the snapshot ----
        const auto c3 = session.gainCurveMapping(take3);
        require(c3.has_value(), "D77 UI: the cello's mapping");
        require(session.setGainCurve(take3, { { 0.3, 0, 0 }, { 2.2, 0, 0 }, { 2.7, -9, 0 }, { 3.6, -9, 0 }, { 4.1, 0, -0.25 }, { 6.6, 4, 0 }, { 8.6, 4, 0 } }).wasOk()
                && session.setGainCurve(tempPart, { { 5.0, 0, 0 }, { 5.6, -12, 0 }, { 8.0, -12, 0 }, { 8.6, 0, 0 } }).wasOk(), "D77 UI: two curves");
        main.refresh();
        if (renders != juce::File())
        {
            UI::loadWaveforms(main);
            UI::write(main.arrangement.createComponentSnapshot(UI::rowsArea(main, { celloTrack, tempTrack, padTrack }).expanded(0, 4)), renders.getChildFile("gain-lines.png"));
        }

        // ---- Reset Gain Curve through the registry ----
        require(session.selectPart(tempPart) && main.commands.invoke(command::resetGainCurve) && session.gainCurvePoints(tempPart).empty(),
                "D77 UI: Reset Gain Curve");
        require(session.undo() && session.gainCurvePoints(tempPart).size() == 4, "D77 UI: undo it");

        // ---- The audio editor shows the line ----
        require(session.selectPart(take3), "D77 UI: the cello selected");
        main.refresh();
        require(main.commands.invoke(command::openPart) && main.audioEditorShown(), "D77 UI: the audio editor opens");
        require(!session.showEditorGainLines() && main.commands.invoke(command::showEditorGainLines) && session.showEditorGainLines()
                && session.showGainLines(), "D77 UI: the editor's gain lines are its own; the arrangement's stay on");
        main.refresh();
        UI::pump(50);
        if (renders != juce::File())
        {
            for (int i = 0; i < 200 && !main.audioPanel.thumbnailsReady(); ++i) UI::pump(10);
            UI::write(main.audioPanel.createComponentSnapshot(main.audioPanel.getLocalBounds()), renders.getChildFile("gain-editor.png"));
        }
        // Cmd-click on the line in the editor adds a point (Draw), one undo step.
        {
            auto& panel = main.audioPanel;
            const auto body = panel.laneBody(0).toFloat().reduced(0, 2);
            const auto x = panel.xOf(panel.lanes[0].start + 1.0);
            const juce::Point<float> press { x, body.getBottom() - static_cast<float>(gainCurve::positionOf(2.0)) * body.getHeight() };
            const auto before = session.gainCurvePoints(take3).size();
            panel.mouseDown(UI::event(panel, press, mods(juce::ModifierKeys::commandModifier)));
            panel.mouseUp(UI::event(panel, press, {}));
            require(session.gainCurvePoints(take3).size() == before + 1, "D77 UI: Cmd-click in the audio editor adds a point");
            require(session.undo() && session.gainCurvePoints(take3).size() == before, "D77 UI: one undo step");
        }
        // Three drags in the arrangement, then three Cmd+Z with the timeline focused.
        {
            require(session.showGainLines(), "D77 UI: lines shown for the arrangement drags");
            std::vector<std::vector<gainCurve::Point>> states { session.gainCurvePoints(take3) };
            for (int k = 0; k < 3; ++k)
            {
                main.refresh();
                const auto lane = session.gainLanePoints(take3);
                const auto r = rectOf(take3);
                const auto b = band(r);
                const juce::Point<float> on { r.getX() + static_cast<float>(lane[1].beat * main.arrangement.timelineScale()), b.getBottom() - static_cast<float>(lane[1].value) * b.getHeight() };
                timeline.mouseDown(UI::event(timeline, on, mods(0)));
                timeline.mouseDrag(UI::event(timeline, on.translated(0, 4.0f), mods(0)));
                timeline.mouseDrag(UI::event(timeline, on.translated(0, 8.0f), mods(0)));
                timeline.mouseUp(UI::event(timeline, on.translated(0, 8.0f), {}));
                UI::pump(30);
                states.push_back(session.gainCurvePoints(take3));
                require(states.back() != states[states.size() - 2], "D77 UI: each arrangement drag changes the curve");
            }
            UI::pump(800); // the app's timers (gain stage follower, Tracktion's transaction timer) run meanwhile
            const auto undoKey = juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0);
            for (int k = 3; k > 0; --k)
            {
                if (!timeline.keyPressed(undoKey)) main.commands.manager.getKeyMappings()->keyPressed(undoKey, &timeline);
                UI::pump(50);
                require(session.gainCurvePoints(take3) == states[static_cast<size_t>(k - 1)],
                        (juce::String("D77 UI: arrangement Cmd+Z number ") + juce::String(4 - k) + " returns its step").toRawUTF8());
            }
        }
        // Three drags in the editor, then three Cmd+Z: each returns one step.
        {
            auto& panel = main.audioPanel;
            std::vector<std::vector<gainCurve::Point>> states { session.gainCurvePoints(take3) };
            for (int k = 0; k < 3; ++k)
            {
                const auto context = panel.gainContext(0);
                const auto lane = session.gainLanePoints(take3, true);
                const juce::Point<float> on { context.frame.x(lane[1].beat), context.frame.y(lane[1].value) };
                panel.mouseDown(UI::event(panel, on, mods(0)));
                panel.mouseDrag(UI::event(panel, on.translated(0, 4.0f), mods(0)));
                panel.mouseDrag(UI::event(panel, on.translated(0, 8.0f), mods(0)));
                panel.mouseUp(UI::event(panel, on.translated(0, 8.0f), {}));
                states.push_back(session.gainCurvePoints(take3));
                require(states.back() != states[states.size() - 2], "D77 UI: each editor drag changes the curve");
            }
            const auto undoKey = juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0);
            for (int k = 3; k > 0; --k)
            {
                if (!panel.keyPressed(undoKey)) main.commands.manager.getKeyMappings()->keyPressed(undoKey, &panel);
                UI::pump(50);
                require(session.gainCurvePoints(take3) == states[static_cast<size_t>(k - 1)],
                        (juce::String("D77 UI: Cmd+Z number ") + juce::String(4 - k) + " returns its step").toRawUTF8());
            }
        }
        // A point dragged in the editor, then Cmd+Z with the editor focused: the point returns, on screen too.
        {
            auto& panel = main.audioPanel;
            const auto context = panel.gainContext(0);
            const auto lane = session.gainLanePoints(take3, true);
            const juce::Point<float> on { context.frame.x(lane[1].beat), context.frame.y(lane[1].value) };
            const auto was = session.gainCurvePoints(take3);
            panel.mouseDown(UI::event(panel, on, mods(juce::ModifierKeys::altModifier & 0)));
            panel.mouseDrag(UI::event(panel, on.translated(0, 20.0f), mods(0)));
            panel.mouseUp(UI::event(panel, on.translated(0, 20.0f), {}));
            require(session.gainCurvePoints(take3) != was, "D77 UI: the editor drag moved a point");
            const auto undoKey = juce::KeyPress('z', juce::ModifierKeys::commandModifier, 0);
            if (!panel.keyPressed(undoKey)) main.commands.manager.getKeyMappings()->keyPressed(undoKey, &panel);
            UI::pump(50);
            require(session.gainCurvePoints(take3) == was, "D77 UI: Cmd+Z in the editor returns the point");
            const auto shown = panel.gainEditor.pointsFor(session, take3.getParent(), ProjectSession::gainLaneSecondsKey, take3);
            require(shown.size() == lane.size() && std::abs(shown[1].value - lane[1].value) < 1.0e-6, "D77 UI: the editor draws the returned point");
        }
        // Several points: a marquee in the audio editor, then Delete; Shift-click in the arrangement, then Delete.
        {
            auto& panel = main.audioPanel;
            const auto all = session.gainCurvePoints(take3).size();
            const auto body = panel.laneBody(0).toFloat();
            const juce::Point<float> from { panel.xOf(panel.lanes[0].start) + 2.0f, body.getY() + 2.0f },
                                     to { panel.xOf(panel.lanes[0].start + panel.lanes[0].length) - 2.0f, body.getBottom() - 2.0f };
            panel.mouseDown(UI::event(panel, from, mods(0)));
            panel.mouseDrag(UI::event(panel, to, mods(0)));
            panel.mouseUp(UI::event(panel, to, {}));
            require(panel.hasSelection() && main.commands.enabled(command::deleteAudioMarkers), "D77 UI: a marquee selects the editor's gain points");
            require(panel.keyPressed(juce::KeyPress(juce::KeyPress::deleteKey)) && session.gainCurvePoints(take3).size() < all,
                    "D77 UI: Delete removes the selected gain points");
            require(session.undo() && session.gainCurvePoints(take3).size() == all, "D77 UI: one undo step");
            main.refresh();
            const auto lane = session.gainLanePoints(take3);
            const auto r = rectOf(take3);
            const auto b = band(r);
            const auto pointOnScreen = [&](size_t i)
            { return juce::Point<float> { r.getX() + static_cast<float>(lane[i].beat * main.arrangement.timelineScale()),
                                          b.getBottom() - static_cast<float>(lane[i].value) * b.getHeight() }; };
            for (const auto& [i, extra] : { std::pair { size_t { 2 }, 0 }, std::pair { size_t { 3 }, static_cast<int>(juce::ModifierKeys::shiftModifier) } })
            {
                timeline.mouseDown(UI::event(timeline, pointOnScreen(i), mods(extra)));
                timeline.mouseUp(UI::event(timeline, pointOnScreen(i), {}));
            }
            require(main.commands.invoke(command::deleteSelection) && session.gainCurvePoints(take3).size() == all - 2,
                    "D77 UI: Shift-click selects two points; the registry's Delete removes them");
            require(session.undo() && session.gainCurvePoints(take3).size() == all, "D77 UI: one undo step");
            // Hidden: the editor draws and edits no line; the header toggle shows it again.
            require(main.commands.invoke(command::showEditorGainLines) && !session.showEditorGainLines() && !panel.gainButtons[0]->getToggleState()
                    && session.showGainLines(), "D77 UI: the editor's Gain lines off; the arrangement keeps its own");
            const juce::Point<float> press { panel.xOf(panel.lanes[0].start + 1.0), panel.laneBody(0).getCentreY() * 1.0f };
            panel.mouseDown(UI::event(panel, press, mods(juce::ModifierKeys::commandModifier)));
            panel.mouseUp(UI::event(panel, press, {}));
            require(session.gainCurvePoints(take3).size() == all, "D77 UI: with the lines hidden the editor adds no point");
            panel.gainButtons[0]->triggerClick();
            UI::pump(20);
            require(session.showEditorGainLines() && panel.gainButtons[0]->getToggleState(), "D77 UI: the editor's toggle shows them again");
            // The arrangement's toggle leaves the editor alone.
            require(main.commands.invoke(command::showGainLines) && !session.showGainLines() && session.showEditorGainLines()
                    && panel.gainButtons[0]->getToggleState() && !main.arrangement.gainLinesButton.getToggleState(), "D77 UI: the arrangement's toggle is its own");
            require(main.commands.invoke(command::showGainLines) && session.showGainLines(), "D77 UI: arrangement lines back on");
        }
        // The flat line in the audio editor: the part gain, undone through the registry's Undo.
        {
            require(session.selectPart(take4), "D77 UI: the second take selected");
            main.refresh();
            auto& panel = main.audioPanel;
            require(panel.shownParts() == std::vector<juce::ValueTree> { take4 }, "D77 UI: the editor shows the second take");
            const auto body = panel.laneBody(0).toFloat().reduced(0, 2);
            const juce::Point<float> press { panel.xOf(panel.lanes[0].start + 1.0), body.getBottom() - static_cast<float>(gainCurve::positionOf(-3.0)) * body.getHeight() };
            const auto before = session.partGainDb(take4);
            panel.mouseDown(UI::event(panel, press, mods(0)));
            panel.mouseDrag(UI::event(panel, press.translated(0, -10.0f), mods(0)));
            panel.mouseDrag(UI::event(panel, press.translated(0, -25.0f), mods(0)));
            panel.mouseUp(UI::event(panel, press.translated(0, -25.0f), {}));
            require(session.partGainDb(take4) > before + 1.0, "D77 UI: the editor's flat line raises the part gain");
            require(main.commands.enabled(command::undo) && main.commands.invoke(command::undo) && std::abs(session.partGainDb(take4) - before) < 1.0e-4,
                    (juce::String("D77 UI: Undo restores the editor's part gain (") + juce::String(session.partGainDb(take4), 2) + " dB)").toRawUTF8());
        }
        juce::ignoreUnused(padPart);
        // A copy of the fixture for driving the app by hand: COMPOSER_D77_FIXTURE names the .composer file to write.
        if (const auto target = juce::SystemStats::getEnvironmentVariable("COMPOSER_D77_FIXTURE", {}); target.isNotEmpty())
            require(session.save(juce::File(target)).wasOk(), "D77 UI: the fixture saved");
        std::cout << "D77 UI: every check passed" << std::endl;
    }
};
}
