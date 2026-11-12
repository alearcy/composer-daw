#pragma once
#include "ChordLane.h"
#include "ChordEditor.h"
// D06.1 — the chord lane: the session model, file safety, save/reopen, lane gestures, the editor
// and the registry commands. The pure model is covered by Tests/ChordTests.cpp.

namespace composer
{
struct ChordChecks
{
    static constexpr int label = 100;
    static constexpr double scale = 18;
    static juce::MouseEvent event(juce::Component& target, juce::Point<float> point, int mods = 0, int clicks = 1)
    {
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), point,
            juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | mods), 1.0f, 0, 0, 0, 0,
            &target, &target, juce::Time::getCurrentTime(), point, juce::Time::getCurrentTime(), clicks, false);
    }
    static void drag(ChordLane& lane, juce::Point<float> from, juce::Point<float> to, int mods = 0)
    {
        lane.mouseDown(event(lane, from, mods));
        for (int i = 1; i <= 6; ++i) lane.mouseDrag(event(lane, from + (to - from) * (i / 6.0f), mods));
        lane.mouseUp(event(lane, to, mods));
    }
    static bool near(double a, double b) { return std::abs(a - b) <= 1.0e-4; }
    static chord::Chord named(const char* text) { return *chord::parse(text); }

    static void session(const juce::File& directory)
    {
        ProjectSession s(directory.getChildFile("Chords"));
        require(s.chords().empty() && s.scaleChanges().empty() && s.scaleAt(10) == chord::Scale {},
                "A new document has no chords and C major in force");
        int first = 0, second = 0;
        require(s.addChord(0, 4, named("C"), &first).wasOk() && s.addChord(4, 8, named("G7"), &second).wasOk()
                    && first == 1 && second == 2 && s.chords().size() == 2,
                "Chords are added with the first free ids");
        require(s.addChord(4, 4, named("F")).failed() && s.addChord(-1, 2, named("F")).failed(),
                "Empty and negative chords are refused");
        int covering = 0;
        require(s.addChord(2, 6, named("Am"), &covering).wasOk(), "A chord added over two others");
        auto lane = s.chords();
        require(lane.size() == 3 && near(lane[0].end, 2) && lane[1].id == covering && near(lane[2].start, 6),
                "trims the earlier and the later chord it covers");
        s.undo();
        require(s.chords().size() == 2 && near(s.chords()[0].end, 4), "One undo restores both neighbours");
        auto moved = *s.chordById(2);
        moved.start = 12; moved.end = 16;
        require(s.updateChords({ moved }, "Move chord").wasOk() && near(s.chordById(2)->start, 12), "A chord moves");
        require(s.removeChords({ 1 }).wasOk() && s.chords().size() == 1 && s.removeChords({ 9 }).failed(), "Chords are removed");
        s.undo();
        require(s.chords().size() == 2, "Undo restores a removed chord");

        int key = 0;
        require(s.addScaleChange(32, { 9, chord::Mode::harmonicMinor }, &key).wasOk() && s.scaleAt(31) == chord::Scale {}
                    && s.scaleAt(33).key == 9,
                "A scale change is in force from its start");
        int again = 0;
        require(s.addScaleChange(32, { 2, chord::Mode::dorian }, &again).wasOk() && again == key && s.scaleChanges().size() == 1
                    && s.scaleAt(40).mode == chord::Mode::dorian,
                "A change at an existing start replaces its scale");
        auto change = s.scaleChanges().front();
        int other = 0;
        require(s.addScaleChange(16, {}, &other).wasOk(), "A second change");
        change.start = 16;
        require(s.updateScaleChange(change).failed(), "Two changes never share a start");
        require(s.removeScaleChanges({ other }).wasOk() && s.scaleChanges().size() == 1, "A scale change is removed");

        require(!s.chordLaneShown(), "A new document hides the chord track");
        s.setChordLaneShown(true);
        s.setChordLaneHeight(120);
        s.setChordLaneCollapsed(true);
        s.setChordLaneArmed(true);
        const auto file = directory.getChildFile("Chords.composer");
        const auto chordsBefore = s.chords();
        const auto scalesBefore = s.scaleChanges();
        require(s.save(file).wasOk() && s.newComposition().wasOk() && s.chords().empty() && !s.chordLaneArmed()
                    && s.chordLaneHeight() == chord::defaultHeight,
                "Save, then a new document at the defaults");
        require(s.open(file).wasOk() && s.chords() == chordsBefore && s.scaleChanges() == scalesBefore,
                "Chords and scale changes survive save and reopen");
        require(s.chordLaneShown() && s.chordLaneHeight() == 120 && s.chordLaneCollapsed() && s.chordLaneArmed(),
                "Shown, height, collapsed and armed state survive save and reopen");

        // A hostile or damaged file: values out of range are clamped or the item is skipped.
        auto list = s.edit->state.getChildWithName("COMPOSERCHORDS");
        list.appendChild(juce::ValueTree("CHORD", { { "id", 7 }, { "start", 20 }, { "end", 24 }, { "root", 40 }, { "quality", 99 },
                                                   { "extension", -3 }, { "alterations", 0xffff }, { "bass", 77 } }), nullptr);
        list.appendChild(juce::ValueTree("CHORD", { { "id", 8 }, { "start", 30 }, { "end", 29 } }), nullptr);
        list.appendChild(juce::ValueTree("CHORD", { { "id", -2 }, { "start", 40 }, { "end", 44 } }), nullptr);
        list.appendChild(juce::ValueTree("SCALE", { { "id", 9 }, { "start", 50 }, { "key", -1 }, { "mode", 42 } }), nullptr);
        const auto damaged = s.chordById(7);
        require(damaged && damaged->chord.root == 4 && damaged->chord.quality == chord::Quality::power
                    && damaged->chord.extension == chord::Extension::none && damaged->chord.alterations < (1 << chord::alterationCount)
                    && damaged->chord.bass == 5 && !s.chordById(8) && !s.chordById(-2),
                "Out-of-range chord fields are clamped; empty or unnamed chords are skipped");
        require(s.scaleAt(51).key == 11 && s.scaleAt(51).mode == chord::Mode::locrian, "Out-of-range scale fields are clamped");
    }

    static void gestures(const juce::File& directory)
    {
        ProjectSession s(directory.getChildFile("ChordLane"));
        ChordLane lane(s, scale);
        require(lane.totalHeight() == 0, "A new document hides the chord track");
        lane.toggleShown();
        lane.setSize(1200, lane.totalHeight());
        lane.setView(label, 0);
        int changes = 0;
        lane.onChanged = [&changes] { ++changes; };
        const float rowY = 15 + 20;
        const auto at = [&lane, rowY](double beat) { return juce::Point<float>(lane.xOf(beat), rowY); };
        require(lane.totalHeight() == chord::defaultHeight, "The lane opens at its default height");

        // Select tool on empty space: nothing is added.
        lane.mouseDown(event(lane, at(2)));
        lane.mouseUp(event(lane, at(2)));
        require(s.chords().empty(), "The Select tool does not draw");

        // Draw: a drag draws the range like a part and writes the chord at once; no editor opens.
        lane.setTool(ChordLane::Tool::draw);
        lane.mouseDown(event(lane, at(0.02)));
        for (int i = 1; i <= 6; ++i) lane.mouseDrag(event(lane, at(0.02 + 7.9 * i / 6.0)));
        require(lane.preview && lane.preview->size() == 1 && near(lane.preview->front().end, 8), "The draw ghost follows the drag");
        lane.mouseUp(event(lane, at(7.92)));
        require(s.chords().size() == 1 && near(s.chords()[0].start, 0) && near(s.chords()[0].end, 8) && s.chords()[0].chord == named("C")
                    && !lane.editorOpen() && changes == 1 && lane.selectedChords() == std::vector<int> { 1 },
                "Release writes the tonic over the drawn range and selects it, without opening the editor");
        s.undo();
        require(s.chords().empty(), "One undo removes it");
        s.redo();
        lane.refresh();
        lane.select({ 1 });

        // The editor opens only when asked: a double-click on the chord.
        lane.setTool(ChordLane::Tool::select);
        lane.mouseDoubleClick(event(lane, at(4), 0, 2));
        require(lane.editorOpen(), "Double-clicking a chord opens the editor");
        auto* editor = dynamic_cast<ChordEditor*>(lane.callout->getChildComponent(0));
        require(editor != nullptr && editor->chordValue() == named("C"), "The editor shows the chord");
        editor->roots[2]->onClick();
        editor->qualityButtons[1]->onClick();
        editor->extensionButtons[3]->onClick();
        require(editor->chordValue() == named("Dm9"), "The builder rows set root, quality and extension");
        editor->finish(true);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
        require(s.chords().size() == 1 && s.chords()[0].chord == named("Dm9") && changes == 2, "OK writes the edit in one step");
        lane.mouseDoubleClick(event(lane, at(4), 0, 2));
        dynamic_cast<ChordEditor*>(lane.callout->getChildComponent(0))->finish(false);
        juce::MessageManager::getInstance()->runDispatchLoopUntil(30);
        require(s.chords()[0].chord == named("Dm9") && changes == 2, "Cancel writes nothing");

        // A click with the Draw tool draws one grid step.
        lane.setTool(ChordLane::Tool::draw);
        lane.mouseDown(event(lane, at(10.01)));
        lane.mouseUp(event(lane, at(10.01)));
        require(s.chords().size() == 2 && near(s.chords()[1].end - s.chords()[1].start, s.gridStep(10, scale)) && !lane.editorOpen(),
                "A click draws one grid length");
        s.undo();
        lane.refresh();

        // Select tool: drag the body to move, the edges to lengthen or shorten, as parts.
        lane.setTool(ChordLane::Tool::select);
        drag(lane, at(4), at(6));
        require(near(s.chords()[0].start, 2) && near(s.chords()[0].end, 10), "Dragging a chord moves it on the grid");
        drag(lane, at(10), at(12));
        require(near(s.chords()[0].end, 12), "Dragging the end edge lengthens it");
        drag(lane, at(2), at(4));
        require(near(s.chords()[0].start, 4) && near(s.chords()[0].end, 12), "Dragging the start edge shortens it");
        lane.mouseDown(event(lane, at(6)));
        lane.mouseDrag(event(lane, at(9)));
        require(lane.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)) && !lane.preview, "Escape cancels a drag");
        lane.mouseUp(event(lane, at(9)));
        require(near(s.chords()[0].start, 4), "A cancelled drag writes nothing");

        require(s.addChord(12, 16, named("G7")).wasOk(), "A second chord");
        lane.refresh();
        lane.select({ 1 });
        drag(lane, at(6), at(8));
        const auto moved = s.chords();
        require(moved.size() == 2 && moved[0].id == 1 && near(moved[0].start, 6) && near(moved[0].end, 14)
                    && moved[1].id == 2 && near(moved[1].start, 14) && near(moved[1].end, 16),
                "A chord moved onto another trims it instead of overlapping");
        s.undo();
        lane.refresh();

        // Erase removes the chords it crosses.
        lane.setTool(ChordLane::Tool::erase);
        drag(lane, at(5), at(14));
        require(s.chords().empty(), "Erase removes every chord it crosses in one step");
        s.undo();
        lane.refresh();
        lane.setTool(ChordLane::Tool::select);

        // The scale row: double-click adds a change carrying the scale in force.
        lane.mouseDoubleClick(event(lane, { lane.xOf(16.02f), 7.0f }, 0, 2));
        require(s.scaleChanges().size() == 1 && near(s.scaleChanges()[0].start, 16) && s.scaleChanges()[0].scale == chord::Scale {},
                "Double-clicking the scale row adds a change");
        drag(lane, { lane.xOf(16.5), 7.0f }, { lane.xOf(20.5), 7.0f });
        require(near(s.scaleChanges()[0].start, 20), "A scale change drags along the row");
        require(lane.nameOf(*s.chordById(1)) == "Dm9" && lane.numeralOf(*s.chordById(1)) == "ii9", "Names and numerals come from the scale");

        // Clipboard and the registry actions.
        lane.select({ 1 });
        lane.copySelection(false);
        s.seek(40);
        lane.pasteAtPlayhead();
        require(s.chords().size() == 3 && near(s.chords().back().start, 40), "Paste lands at the playhead");
        lane.select({ 1 });
        lane.duplicateSelection();
        require(s.chords().size() == 3 && near(s.chords()[1].start, 12) && near(s.chords()[1].end, 20)
                    && s.chords()[1].chord == named("Dm9"),
                "Duplicate follows the selection and replaces the chord it covers");
        lane.select({ 1 });
        lane.deleteSelection();
        require(!s.chordById(1), "Delete removes the selected chords");
        s.seek(48);
        lane.addAtPlayhead();
        require(s.chords().back().start == 48 && near(s.chords().back().end, 52) && s.chords().back().chord == named("C"),
                "Add chord at playhead adds a bar of the tonic");
        lane.toggleArm();
        require(s.chordLaneArmed(), "The arm toggles");
        lane.toggleArm();
        lane.toggleCollapsed();
        require(lane.totalHeight() == chord::collapsedHeight, "The lane collapses");
        lane.toggleCollapsed();
    }

    static void editor(const juce::File& directory)
    {
        ProjectSession s(directory.getChildFile("ChordEditor"));
        ChordEditor e(s, named("G7"), {}, "Chord");
        e.extensionButtons[2]->onClick();
        e.majorButtons[0]->onClick();
        require(e.chordValue() == named("Gmaj7"), "maj7 turns the seventh major");
        e.extensionButtons[0]->onClick();
        require(!e.chordValue().majorSeventh && !e.majorButtons[0]->isEnabled(), "maj7 needs a seventh");
        e.qualityButtons[6]->onClick();
        require(e.chordValue() == named("G5") && !e.extensionButtons[2]->isEnabled(), "A power chord takes no extension");
        e.qualityButtons[0]->onClick();
        e.extensionButtons[2]->onClick();
        e.alterationButtons[2]->onClick();
        require(e.chordValue() == named("G7(b9)"), "Alterations add to the chord");
        e.alterationButtons[0]->onClick();
        e.alterationButtons[1]->onClick();
        require((e.chordValue().alterations & chord::flat5) == 0 && (e.chordValue().alterations & chord::sharp5),
                "A fifth is flat or sharp, never both");
        e.diatonicButtons[7 + 4]->onClick();
        require(e.chordValue() == named("G7") && e.diatonicButtons[11]->getToggleState(), "A diatonic button fills the editor");
        bool committed = false, cancelled = false;
        e.onCommit = [&committed](const chord::Chord& c) { committed = c == named("G7"); };
        e.onCancel = [&cancelled] { cancelled = true; };
        require(e.keyPressed(juce::KeyPress(juce::KeyPress::returnKey)) && committed && !cancelled, "Return commits");
        ChordEditor other(s, named("C"), {}, "Chord");
        other.onCancel = [&cancelled] { cancelled = true; };
        require(other.keyPressed(juce::KeyPress(juce::KeyPress::escapeKey)) && cancelled, "Escape cancels");
        {
            bool closed = false;
            auto outside = std::make_unique<ChordEditor>(s, named("C"), chord::Scale {}, "Chord");
            outside->onCancel = [&closed] { closed = true; };
            outside.reset();
            require(closed, "Closing without OK (a click outside) cancels");
        }
    }

    static void commands(const juce::File& directory)
    {
        MainComponent main(directory.getChildFile("ChordCommands"));
        main.setSize(1240, 864);
        for (const auto id : { command::addChordAtPlayhead, command::editChord, command::deleteChord, command::addScaleChangeAtPlayhead,
                               command::toggleChordLaneArm, command::collapseChordLane, command::showChordTrack })
        {
            const auto* entry = main.commands.find(id);
            require(entry != nullptr && entry->category == "Chords" && entry->description.isNotEmpty(),
                    "Every chord command is in the registry under Chords with a description");
        }
        require(!main.arrangement.chordLane().isVisible(), "The chord track starts hidden");
        main.commands.invoke(command::addChordAtPlayhead);
        require(main.session.chords().size() == 1 && main.session.chordLaneShown(), "Add chord at playhead runs from the registry and shows the lane");
        main.commands.invoke(command::showChordTrack);
        require(!main.session.chordLaneShown(), "Show chord track toggles it off again");
        main.commands.invoke(command::toggleChordLaneArm);
        main.refresh();
        require(main.session.chordLaneArmed() && main.recordButton.isEnabled(),
                "Arming the chord track runs from the registry and enables Record without a MIDI track");
    }
};
}

static void checkChords(const juce::File& directory)
{
    composer::ChordChecks::session(directory);
    composer::ChordChecks::gestures(directory);
    composer::ChordChecks::editor(directory);
    composer::ChordChecks::commands(directory);
}
