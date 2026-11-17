#pragma once
#include "AudioEditingUIChecks.h"
#include "SettingsPanel.h"

namespace composer
{
// D70 in the real window: the corner handles beside the D05 trim band, dragging a fade (free, Cmd on the grid)
// with its readout, Option + vertical drag through the shapes with the shape chip, the crossfade's X and its
// hover chip, a removed crossfade's dashed end, the part menu's ticks, the commands and Settings › Editing;
// and the real-component snapshots compared with the approved D70 boards.
struct AudioFadeUIChecks
{
    using UI = AudioEditingUIChecks;
    static juce::ModifierKeys mods(int flags) { return juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | flags); }

    static void run(const juce::File& directory, const juce::File& renders)
    {
        using Shape = tracktion::AudioFadeCurve::Type;
        const auto sources = directory.getChildFile("FadeSources");
        sources.createDirectory();
        const auto temp = AudioEditingChecks::writeWave(sources.getChildFile("Temp mix v3.wav"), 48000, 2, 12.0, 0.6f);
        const auto cello = AudioEditingChecks::writeWave(sources.getChildFile("Cello take 3.wav"), 48000, 1, 9.0, 0.7f);
        const auto room = AudioEditingChecks::writeWave(sources.getChildFile("Room take 1.wav"), 48000, 2, 8.0, 0.4f);

        MainComponent main(directory.getChildFile("AudioFadesUI"));
        main.setSize(1400, 900);
        auto& session = main.session;
        require(session.newComposition().wasOk(), "D70 UI fixture");
        const auto add = [&](const juce::String& name, juce::Colour colour)
        {
            require(session.addAudioTrack().wasOk() && session.renameTrack(session.selectedTrackIdentity(), name).wasOk()
                    && session.setTrackColour(session.selectedTrackIdentity(), colour).wasOk(), "D70 UI: a track");
            return session.selectedTrackIdentity();
        };
        const auto tempTrack = add(juce::String::fromUTF8("Temp — Scene 12"), juce::Colour(0xff6e9ab8));
        const auto celloTrack = add("Solo cello", juce::Colour(0xffa8703a));
        const auto roomTrack = add("Room mics", juce::Colour(0xff8f8a34));
        const auto big = trackHeight::presets[3];
        require(session.setTrackHeights({ { tempTrack, big }, { celloTrack, big }, { roomTrack, big } }).wasOk(), "D70 UI: Big rows");
        main.importAudioFiles({ temp }, tempTrack, 0);
        UI::settle(main);
        main.importAudioFiles({ cello }, celloTrack, 0);
        UI::settle(main);
        main.importAudioFiles({ room }, roomTrack, 0);
        UI::settle(main);
        const auto secondsPx = static_cast<float>(main.arrangement.timelineScale() * session.beatAtSeconds(1.0));
        auto& timeline = main.arrangement.timelineView();
        const auto partRect = [&](const juce::ValueTree& identity)
        {
            for (const auto& p : session.parts()) if (p.identity == identity) return main.arrangement.partBounds(p);
            return juce::Rectangle<float>();
        };
        const auto tempPart = UI::audioOn(session, tempTrack).front().identity;
        require(session.resizePart(tempPart, session.beatAtSeconds(10.0)).wasOk(), "D70 UI: a ten-second temp part");
        main.refresh();

        // ---- The handles: the top corners are fades, the rest of the edge still trims ----
        auto rect = partRect(tempPart);
        const juce::Point<float> inCorner { rect.getX() + 4.0f, rect.getY() + 4.0f }, outCorner { rect.getRight() - 4.0f, rect.getY() + 4.0f };
        require(main.arrangement.fadeHandleAt(inCorner) && main.arrangement.fadeHandleAt(outCorner), "D70 UI: a fade handle in each top corner");
        require(!main.arrangement.fadeHandleAt({ rect.getX() + 3.0f, rect.getCentreY() }) && main.arrangement.audioTrimBandAt({ rect.getX() + 3.0f, rect.getCentreY() }),
                "D70 UI: below the handle the edge still trims");

        // ---- Dragging the fade in: free, with its readout; one undo step ----
        timeline.mouseDown(UI::event(timeline, inCorner, mods(0)));
        timeline.mouseDrag(UI::event(timeline, inCorner.translated(1.4f * secondsPx, 0), mods(0)));
        require(main.arrangement.fadeDragPreview() && std::abs(*main.arrangement.fadeDragPreview() - 1.4) < 2.0 / secondsPx,
                ("D70 UI: the drag previews a 1.4 s fade in: " + (main.arrangement.fadeDragPreview() ? juce::String(*main.arrangement.fadeDragPreview()) : juce::String("none"))).toRawUTF8());
        if (renders != juce::File())
        {
            renders.createDirectory();
            UI::loadWaveforms(main);
            UI::write(main.arrangement.createComponentSnapshot(UI::rowsArea(main, { tempTrack }).expanded(0, 24)), renders.getChildFile("fade-drag.png"));
        }
        timeline.mouseUp(UI::event(timeline, inCorner.translated(1.4f * secondsPx, 0), {}));
        require(std::abs(session.audioPart(tempPart)->fadeInSeconds - 1.4) < 2.0 / secondsPx && session.audioPart(tempPart)->fadeInShape == Shape::convex,
                "D70 UI: the release sets the fade in, Convex");
        require(session.undo() && session.audioPart(tempPart)->fadeInSeconds == 0 && session.redo(), "D70 UI: the drag is one undo step");
        main.refresh();

        // ---- Cmd snaps the fade out's start to the grid ----
        timeline.mouseDown(UI::event(timeline, outCorner, mods(0)));
        const auto dragTo = outCorner.translated(-2.3f * secondsPx, 0);
        timeline.mouseDrag(UI::event(timeline, dragTo, mods(juce::ModifierKeys::commandModifier)));
        const auto snapped = main.arrangement.fadeDragPreview();
        timeline.mouseUp(UI::event(timeline, dragTo, {}));
        {
            const auto view = *session.audioPart(tempPart);
            const auto startBeat = session.beatAtSeconds(view.startSeconds + view.lengthSeconds - view.fadeOutSeconds);
            require(snapped && std::abs(view.fadeOutSeconds - *snapped) < 1.0e-9
                    && std::abs(session.snapToGrid(startBeat, main.arrangement.timelineScale()) - startBeat) < 1.0e-6,
                    "D70 UI: with Cmd the fade out starts on a grid line");
        }

        // ---- Option + vertical drag on the fade in's curve steps its shape ----
        main.refresh();
        rect = partRect(tempPart);
        {
            const auto view = *session.audioPart(tempPart);
            const auto x = rect.getX() + static_cast<float>(view.fadeInSeconds) * secondsPx / 2;
            const juce::Point<float> onCurve { x, rect.getBottom() - tracktion::AudioFadeCurve::alphaToGainForType(Shape::convex, 0.5f) * rect.getHeight() };
            require(main.arrangement.fadeShapeAt(onCurve) && !main.arrangement.fadeShapeAt({ x, rect.getBottom() - 2.0f }),
                    "D70 UI: the shape target is the curve, not the audio under it");
            timeline.mouseDown(UI::event(timeline, onCurve, mods(juce::ModifierKeys::altModifier)));
            timeline.mouseDrag(UI::event(timeline, onCurve.translated(0, -13.0f), mods(juce::ModifierKeys::altModifier)));
            if (renders != juce::File())
            {
                UI::loadWaveforms(main);
                UI::write(main.arrangement.createComponentSnapshot(UI::rowsArea(main, { tempTrack }).expanded(0, 26)), renders.getChildFile("fade-shape.png"));
            }
            timeline.mouseUp(UI::event(timeline, onCurve.translated(0, -13.0f), {}));
            require(session.audioPart(tempPart)->fadeInShape == Shape::concave, "D70 UI: one step up from Convex is Concave");
            // The curve is Concave now: press on it where it is drawn.
            const juce::Point<float> onConcave { x, rect.getBottom() - tracktion::AudioFadeCurve::alphaToGainForType(Shape::concave, 0.5f) * rect.getHeight() };
            require(main.arrangement.fadeShapeAt(onConcave), "D70 UI: the target follows the redrawn curve");
            timeline.mouseDown(UI::event(timeline, onConcave, mods(juce::ModifierKeys::altModifier)));
            timeline.mouseDrag(UI::event(timeline, onConcave.translated(0, 37.0f), mods(juce::ModifierKeys::altModifier)));
            timeline.mouseUp(UI::event(timeline, onConcave.translated(0, 37.0f), {}));
            require(session.audioPart(tempPart)->fadeInShape == Shape::sCurve, ("D70 UI: three steps down from Concave wrap to S-curve: "
                    + juce::String((int) session.audioPart(tempPart)->fadeInShape) + " in " + juce::String(session.audioPart(tempPart)->fadeInSeconds)).toRawUTF8());
            require(session.undo() && session.audioPart(tempPart)->fadeInShape == Shape::concave, "D70 UI: a shape gesture is one undo step");
        }

        // ---- The part menu ticks the shared shape; the shape rows are registry commands ----
        {
            require(session.selectPart(tempPart), "D70 UI: select the temp part");
            const auto menu = main.arrangement.partMenu(tempPart);
            bool concaveTicked = false, crossfadeDisabled = false;
            for (juce::PopupMenu::MenuItemIterator it(menu); it.next();)
            {
                const auto& item = it.getItem();
                if (item.text == "Fade In Shape" && item.subMenu)
                    for (juce::PopupMenu::MenuItemIterator sub(*item.subMenu); sub.next();)
                        if (sub.getItem().text == "Concave") concaveTicked = sub.getItem().isTicked && sub.getItem().itemID == command::fadeInConcave;
                if (item.text == "Crossfade Shape") crossfadeDisabled = !item.isEnabled;
            }
            require(concaveTicked && crossfadeDisabled, "D70 UI: Fade In Shape ticks Concave; Crossfade Shape is disabled without a crossfade");
            require(session.seek(session.beatAtSeconds(5.0)).wasOk() && main.commands.enabled(command::fadeInToPlayhead)
                    && main.commands.invoke(command::fadeInToPlayhead) && std::abs(session.audioPart(tempPart)->fadeInSeconds - 5.0) < 1.0e-3,
                    "D70 UI: Fade In to Playhead through the registry");
            require(session.undo(), "D70 UI: undo it");
        }

        // ---- A crossfade: the X across the overlap, the hover chip; Option-drag toggles Equal gain ----
        const auto celloA = UI::audioOn(session, celloTrack).front().identity;
        require(session.resizePart(celloA, session.beatAtSeconds(4.0)).wasOk() && session.duplicatePart(celloA).wasOk(), "D70 UI: a second cello part");
        const auto celloB = session.selectedArrangementParts().front();
        require(session.moveParts({ celloB }, 0, -session.beatAtSeconds(0.8)).wasOk() && std::abs(session.audioPart(celloB)->overlapInSeconds - 0.8) < 1.0e-6
                && session.audioPart(celloB)->fadeInSeconds > 0, "D70 UI: an overlap crossfades");
        // The room parts overlap with the crossfade removed: they sum, the hidden end dashed.
        const auto roomA = UI::audioOn(session, roomTrack).front().identity;
        require(session.resizePart(roomA, session.beatAtSeconds(5.0)).wasOk() && session.duplicatePart(roomA).wasOk(), "D70 UI: a second room part");
        const auto roomB = session.selectedArrangementParts().front();
        require(session.moveParts({ roomB }, 0, -session.beatAtSeconds(1.0)).wasOk() && session.removeAudioFades({ roomB }).wasOk()
                && session.audioPart(roomB)->overlapInSeconds > 0 && session.audioPart(roomB)->fadeInSeconds == 0, "D70 UI: a summed overlap");
        require(session.seek(0).wasOk() && session.selectPart(celloA), "D70 UI: the playhead home, select the first cello part");
        main.refresh();
        rect = partRect(celloB);
        const juce::Point<float> inOverlap { rect.getX() + 0.4f * secondsPx, rect.getCentreY() };
        timeline.mouseMove(UI::event(timeline, inOverlap, {}));
        if (renders != juce::File())
        {
            UI::loadWaveforms(main);
            UI::write(main.arrangement.createComponentSnapshot(UI::rowsArea(main, { tempTrack, celloTrack, roomTrack }).expanded(0, 24)),
                      renders.getChildFile("crossfades.png"));
        }
        {
            const juce::Point<float> onCurve { inOverlap.x, rect.getBottom() - tracktion::AudioFadeCurve::alphaToGainForType(Shape::convex, 0.5f) * rect.getHeight() };
            require(main.arrangement.fadeShapeAt(onCurve), "D70 UI: the crossfade's curves are a shape target");
            timeline.mouseDown(UI::event(timeline, onCurve, mods(juce::ModifierKeys::altModifier)));
            timeline.mouseDrag(UI::event(timeline, onCurve.translated(0, -13.0f), mods(juce::ModifierKeys::altModifier)));
            timeline.mouseUp(UI::event(timeline, onCurve.translated(0, -13.0f), {}));
            require(session.audioPart(celloB)->fadeInShape == Shape::linear && session.audioPart(celloA)->fadeOutShape == Shape::linear,
                    "D70 UI: Option-drag on a crossfade makes both sides Equal gain");
            require(!main.arrangement.fadeHandleAt({ rect.getX() + 4.0f, rect.getY() + 4.0f }), "D70 UI: a crossfaded edge has no handle");
        }

        // ---- Moving a part draws its crossfades live: formed, followed and gone before the release ----
        {
            // Option keeps the move off the grid so the offsets are exact; the press is on the part's body.
            const auto alt = mods(juce::ModifierKeys::altModifier);
            const auto press = partRect(celloA).getCentre().translated(-0.5f * secondsPx, 0);
            const auto dragBy = [&](double seconds) { timeline.mouseDrag(UI::event(timeline, press.translated(static_cast<float>(seconds) * secondsPx, 0), alt)); };
            timeline.mouseDown(UI::event(timeline, press, alt));
            dragBy(2.0); // cello A 2–6 s over cello B 3.2–7.2 s
            require(std::abs(main.arrangement.crossfadeShown(celloB) - 2.8) < 1.0e-3 && std::abs(session.audioPart(celloB)->overlapInSeconds - 0.8) < 1.0e-6,
                    ("D70 UI: mid-drag the changed overlap is drawn crossfaded, nothing committed: "
                     + juce::String(main.arrangement.crossfadeShown(celloB))).toRawUTF8());
            dragBy(8.0); // 8–12 s: apart
            require(main.arrangement.crossfadeShown(celloB) == 0 && main.arrangement.crossfadeShown(celloA) == 0,
                    "D70 UI: dragged apart, the crossfade is gone before the release");
            dragBy(6.0); // 6–10 s: now cello A starts inside cello B's end
            require(std::abs(main.arrangement.crossfadeShown(celloA) - 1.2) < 1.0e-3 && main.arrangement.crossfadeShown(celloB) == 0,
                    "D70 UI: overlapping from the other side, the crossfade forms on the later part");
            if (renders != juce::File())
            {
                UI::loadWaveforms(main);
                UI::write(main.arrangement.createComponentSnapshot(UI::rowsArea(main, { celloTrack }).expanded(0, 4)), renders.getChildFile("crossfade-move.png"));
            }
            timeline.mouseUp(UI::event(timeline, press.translated(6.0f * secondsPx, 0), {}));
            require(std::abs(session.audioPart(celloA)->overlapInSeconds - 1.2) < 1.0e-3 && std::abs(session.audioPart(celloA)->fadeInSeconds - 1.2) < 1.0e-3
                    && session.audioPart(celloB)->fadeInSeconds == 0 && std::abs(main.arrangement.crossfadeShown(celloA) - 1.2) < 1.0e-3,
                    "D70 UI: released, the move commits what was drawn");
            // Cello A now comes before cello B in the track's part order yet lies later in time: the crossfade
            // on it is still the Option-drag target under the earlier part, with the shape chip.
            int a = -1, b = -1, i = 0;
            for (const auto& p : session.parts()) { if (p.identity == celloA) a = i; if (p.identity == celloB) b = i; ++i; }
            const auto later = partRect(celloA);
            const juce::Point<float> onCurve { later.getX() + 0.6f * secondsPx, later.getBottom() - tracktion::AudioFadeCurve::alphaToGainForType(Shape::convex, 0.5f) * later.getHeight() };
            require(main.arrangement.fadeShapeAt(onCurve), ("D70 UI: the crossfade is the shape target whichever part is on top (order "
                    + juce::String(a) + ", " + juce::String(b) + ")").toRawUTF8());
            timeline.mouseDown(UI::event(timeline, onCurve, alt));
            timeline.mouseDrag(UI::event(timeline, onCurve.translated(0, -13.0f), alt));
            const auto chip = main.arrangement.fadeShapeChip();
            require(chip && chip->getBottom() <= later.getY(), "D70 UI: Option-drag on a crossfade shows the shape chip above the part");
            timeline.mouseUp(UI::event(timeline, onCurve.translated(0, -13.0f), {}));
            require(session.audioPart(celloA)->fadeInShape == Shape::linear, "D70 UI: one step from Equal power is Equal gain");
            require(session.undo() && session.undo() && std::abs(session.audioPart(celloB)->overlapInSeconds - 0.8) < 1.0e-6, "D70 UI: undo the shape and the move");
        }

        // ---- Settings › Editing: the anti-click checkbox runs its command; never in the document ----
        {
            main.showSettings(MainComponent::settingsEditing);
            auto* panel = main.settingsWindow ? dynamic_cast<SettingsPanel*>(main.settingsWindow->getContentComponent()) : nullptr;
            require(panel != nullptr && panel->page() != nullptr, "D70 UI: Settings opens on Editing");
            panel->setSearch("anti");
            require(panel->matches().contains("Editing/Anti-click fades"),
                    ("D70 UI: the search finds Anti-click fades in Editing: " + panel->matches().joinIntoString(", ")).toRawUTF8());
            panel->setSearch({});
            panel->showCategory(MainComponent::settingsEditing);
            juce::ToggleButton* toggle = nullptr;
            std::function<void(juce::Component&)> find = [&](juce::Component& c)
            {
                if (auto* t = dynamic_cast<juce::ToggleButton*>(&c); t && t->getTitle() == "Anti-click fades on audio parts") toggle = t;
                for (auto* child : c.getChildren()) find(*child);
            };
            find(*panel->page());
            require(toggle != nullptr && !toggle->getToggleState(), "D70 UI: the Editing page has the anti-click checkbox, off");
            const bool wasModified = session.isModified();
            toggle->onClick();
            require(session.antiClickFades() && toggle->getToggleState() && session.isModified() == wasModified, "D70 UI: the checkbox turns anti-click on, the document untouched");
            if (renders != juce::File())
                UI::write(panel->createComponentSnapshot(panel->getLocalBounds()), renders.getChildFile("settings-anti-click.png"));
            require(main.commands.invoke(command::antiClickFades) && !session.antiClickFades(), "D70 UI: the command turns it off again");
            main.settingsWindow.reset();
        }
        std::cout << "D70 fades and crossfades window checks PASS\n";
    }
};
}
