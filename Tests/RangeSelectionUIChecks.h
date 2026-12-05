#pragma once
#include "AudioFadeUIChecks.h"

namespace composer
{
// D112 in the real window: the Range tool, Select's part zones and Control-drag make the same range; a click
// places the cursor and Tab moves it; Escape clears; Delete and Duplicate act on the range; the commands are in the
// registry with their keys; and a real-component snapshot to compare with the approved mockup.
struct RangeSelectionUIChecks
{
    using UI = AudioEditingUIChecks;
    static juce::ModifierKeys mods(int flags) { return juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | flags); }

    static void run(const juce::File& directory, const juce::File& renders)
    {
        directory.createDirectory();
        const auto wave = AudioEditingChecks::writeWave(directory.getChildFile("Room take.wav"), 48000, 2, 8.0, 0.5f);
        MainComponent main(directory.getChildFile("RangeUI"));
        main.setSize(1600, 900);
        auto& session = main.session;
        const bool zonesBefore = session.partZones();
        const auto modeBefore = session.tabTargetMode();
        require(modeBefore == range::Target::transient, "D112 UI: Tab goes to transients by default");
        session.setPartZones(false);
        session.setTabTargetMode(range::Target::zeroCrossing);
        require(session.newComposition().wasOk() && session.addTrack().wasOk() && session.addAudioTrack().wasOk(), "D112 UI fixture");
        const auto audioTrack = session.selectedTrackIdentity();
        main.importAudioFiles({ wave }, audioTrack, 0);
        UI::settle(main);
        std::vector<juce::ValueTree> midi;
        for (const auto& p : session.parts()) if (!p.audio) midi.push_back(p.identity);
        require(session.deleteParts(midi).wasOk() && session.addPart(0, 0, 16).wasOk(), "D112 UI: a MIDI part");
        const auto midiTrack = session.trackIdentity(0);
        require(session.setTrackHeights({ { midiTrack, trackHeight::presets[3] }, { audioTrack, trackHeight::presets[3] } }).wasOk(), "D112 UI: Big rows");
        main.refresh();
        auto& timeline = main.arrangement.timelineView();
        const auto partOn = [&](const juce::ValueTree& track)
        {
            for (const auto& p : session.parts()) if (session.trackIdentity(p.track) == track) return p;
            require(false, "D112 UI: the part exists");
            return PartInfo();
        };
        const auto scale = static_cast<float>(main.arrangement.timelineScale());
        const auto at = [&](const juce::ValueTree& track, double beat, float height)
        {
            const auto rect = main.arrangement.partBounds(partOn(track));
            return juce::Point<float>(rect.getX() + static_cast<float>(beat - partOn(track).start) * scale, rect.getY() + rect.getHeight() * height);
        };
        const auto drag = [&](juce::Point<float> from, juce::Point<float> to, int flags)
        {
            timeline.mouseDown(UI::event(timeline, from, mods(flags)));
            timeline.mouseDrag(UI::event(timeline, to, mods(flags)));
            timeline.mouseUp(UI::event(timeline, to, juce::ModifierKeys(flags)));
        };
        const auto isRange = [&](double start, double end, size_t tracks)
        {
            const auto selection = session.rangeSelection();
            return selection && std::abs(selection->start - start) < 1.0e-6 && std::abs(selection->end - end) < 1.0e-6
                && selection->tracks.size() == tracks;
        };

        // ---- The three gestures ----
        const auto from = at(midiTrack, 4, 0.3f), to = at(audioTrack, 8, 0.3f);
        main.arrangement.performCommand(command::arrangementRange);
        timeline.mouseMove(UI::event(timeline, from, {}));
        require(timeline.getMouseCursor() == style::toolCursor(style::Icon::range), "D112 UI: the Range tool has its own pointer");
        drag(from, to, 0);
        require(isRange(4, 8, 3) && session.selectedArrangementParts().empty(), "D112 UI: the Range tool drags a range over MIDI, a gap and audio");
        session.clearRange();
        main.arrangement.performCommand(command::arrangementSelect);
        drag(from, to, juce::ModifierKeys::ctrlModifier);
        require(isRange(4, 8, 3) && !juce::PopupMenu::dismissAllActiveMenus(), "D112 UI: Control-drag with Select makes the same range, with no menu");
        session.clearRange();
        session.setPartZones(true);
        timeline.mouseMove(UI::event(timeline, from, {}));
        require(timeline.getMouseCursor() == style::toolCursor(style::Icon::range), "D112 UI: the same pointer on the upper half");
        timeline.mouseMove(UI::event(timeline, from, juce::ModifierKeys(juce::ModifierKeys::ctrlModifier)));
        require(timeline.getMouseCursor() == juce::MouseCursor::NormalCursor, "D112 UI: Control keeps the arrow");
        drag(from, to, 0);
        require(isRange(4, 8, 3), "D112 UI: the upper half of a part makes the same range with part zones on");
        session.clearRange();
        const auto lower = at(midiTrack, 4, 0.75f);
        drag(lower, lower.translated(2.0f * scale, 0), 0);
        require(!session.rangeSelection() && std::abs(partOn(midiTrack).start - 2.0) < 1.0e-6, "D112 UI: the lower half still moves the part");
        require(session.undo(), "D112 UI: undo the move");
        session.setPartZones(false);
        main.refresh();
        drag(from, at(midiTrack, 8, 0.3f), 0);
        require(!session.rangeSelection(), "D112 UI: with part zones off the upper half moves");
        require(session.undo(), "D112 UI: undo that move");
        main.refresh();

        // ---- The edit commands and their keys ----
        main.arrangement.performCommand(command::arrangementRange);
        drag(from, to, 0);
        for (const auto id : { command::arrangementRange, command::tabTargetNext, command::tabForward, command::tabBack, command::tabExtendForward,
                               command::tabExtendBack, command::rangeDeleteCloseGap, command::rangeCutCloseGap })
            require(main.commands.find(id) != nullptr, "D112 UI: every range action is in the registry");
        const auto press = [&](const juce::KeyPress& key) { return timeline.keyPressed(key); };
        require(press(juce::KeyPress(juce::KeyPress::backspaceKey)) && session.parts().size() == 4 && isRange(4, 8, 3),
                "D112 UI: Backspace deletes the range and keeps it");
        require(session.undo() && session.parts().size() == 2, "D112 UI: one undo step");
        main.refresh();
        require(press(juce::KeyPress(juce::KeyPress::backspaceKey, juce::ModifierKeys::altModifier, 0)) && session.rangeSelection()->cursor(),
                "D112 UI: Option+Backspace closes the gap");
        require(session.undo(), "D112 UI: undo");
        main.refresh();

        // ---- Cursor, Tab, Escape ----
        const auto click = at(audioTrack, 2, 0.3f);
        timeline.mouseDown(UI::event(timeline, click, mods(0)));
        timeline.mouseUp(UI::event(timeline, click, {}));
        require(isRange(2, 2, 1), "D112 UI: a click places the cursor on one track");
        require(press(juce::KeyPress(juce::KeyPress::tabKey)) && session.rangeSelection()->start > 2.0 && session.rangeSelection()->cursor(),
                "D112 UI: Tab moves the cursor");
        require(press(juce::KeyPress(juce::KeyPress::tabKey, juce::ModifierKeys::altModifier, 0)) && !session.rangeSelection()->cursor(),
                "D112 UI: Option+Tab extends");
        require(press(juce::KeyPress(juce::KeyPress::escapeKey)) && !session.rangeSelection(), "D112 UI: Escape clears the range");
        main.arrangement.performCommand(command::tabTargetNext);
        require(session.tabTargetMode() == range::Target::transient, "D112 UI: the command switches the Tab target");

        if (renders != juce::File())
        {
            renders.createDirectory();
            drag(from, to, 0);
            UI::write(main.createComponentSnapshot(main.getLocalBounds()), renders.getChildFile("range-window.png"));
            timeline.mouseDown(UI::event(timeline, click, mods(0)));
            timeline.mouseUp(UI::event(timeline, click, {}));
            UI::write(main.createComponentSnapshot(main.getLocalBounds()), renders.getChildFile("range-cursor.png"));
        }
        session.setPartZones(zonesBefore);
        session.setTabTargetMode(modeBefore);
        std::cout << "PASS: D112 range selection (window)\n";
    }
};
}
