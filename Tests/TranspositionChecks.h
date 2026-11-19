#pragma once
#include "TransposeLane.h"
#include "ChordLane.h"
// D78 — the global transposition lane: the pure model, the session (events, undo, save/reopen, damaged files, the
// Follow flag with folders, what the playback nodes read, notes out of range, a take recorded under an offset), the
// chord lane's sounding names, the lane's gestures and the registry commands, the track menu and the piano roll's
// Sounds badge. Playback (MIDI through the graph, the renderer, audio parts) is TransportTests --transposition.

namespace composer
{
struct TranspositionChecks
{
    static constexpr double scale = 18;
    static bool near(double a, double b) { return std::abs(a - b) <= 1.0e-6; }
    static juce::MouseEvent event(juce::Component& target, juce::Point<float> point, int mods = 0, int clicks = 1)
    {
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), point,
            juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | mods), 1.0f, 0, 0, 0, 0,
            &target, &target, juce::Time::getCurrentTime(), point, juce::Time::getCurrentTime(), clicks, false);
    }

    static void model()
    {
        using namespace transpose;
        const std::vector<Event> events { { 1, 4, 3 }, { 2, 8, -2 } };
        require(offsetAt(events, 0) == 0 && offsetAt(events, 3.999) == 0 && offsetAt(events, 4) == 3 && offsetAt(events, 7.9) == 3
                    && offsetAt(events, 8) == -2 && offsetAt(events, 100) == -2,
                "D78 the offset in force: 0 before the first event, each event until the next");
        require(offsetText(3) == "+3" && offsetText(0) == "0" && offsetText(-2) == juce::String::fromUTF8("\xe2\x88\x92") + "2",
                "D78 offsets read +3, 0 and a minus sign");
        require(sounding(chord::Scale {}, 3) == chord::Scale { 3, chord::Mode::major } && sounding(chord::Scale { 11, chord::Mode::dorian }, 2).key == 1,
                "D78 a scale sounds at its tonic moved by the offset, the same mode");
        const auto slash = *chord::parse("G7/B");
        require(chord::name(sounding(slash, 3), sounding(chord::Scale {}, 3)) == "Bb7/D", "D78 a chord and its bass sound moved");
        require(clampSemitones(20) == 12 && clampSemitones(-30) == -12, "D78 offsets stay within -12 and +12");
        require(pitchAt({ { 0.0, 0 }, { 1.0, 3 } }, 0.5) == 0 && pitchAt({ { 0.0, 0 }, { 1.0, 3 } }, 1.0) == 3, "D78 the pitch curve");

        HeldNotes held;
        auto on = apply(held, Kind::noteOn, 7, 1, 60, 3);
        require(on.send && on.pitch == 63, "D78 a note on sounds at its pitch plus the offset");
        auto off = apply(held, Kind::noteOff, 7, 1, 60, -5);
        require(off.send && off.pitch == 63 && held.size() == 0, "D78 its note off follows the pitch it started at, whatever the offset now");
        on = apply(held, Kind::noteOn, 7, 1, 126, 3);
        require(!on.send && held.size() == 1, "D78 a note on above 127 is dropped and remembered");
        require(!apply(held, Kind::pressure, 7, 1, 126, 0).send && !apply(held, Kind::noteOff, 7, 1, 126, 0).send && held.size() == 0,
                "D78 its pressure and note off are dropped too");
        require(apply(held, Kind::noteOn, 7, 1, 60, 2).pitch == 62 && apply(held, Kind::noteOn, 8, 1, 60, 5).pitch == 65
                    && apply(held, Kind::noteOff, 8, 1, 60, 0).pitch == 65 && apply(held, Kind::noteOff, 7, 1, 60, 0).pitch == 62,
                "D78 the same pitch from two sources keeps its own offset");
        for (int i = 0; i < 2000; ++i) require(held.start(HeldNotes::keyFor(9, i % 16, i % 128) ^ (std::uint64_t(i) << 24), 60), "D78 the table holds 2000 notes");
        held.clear();
        require(held.size() == 0, "D78 the table clears");
    }

    static void session(const juce::File& directory)
    {
        ProjectSession s(directory.getChildFile("Transposition"));
        require(s.transpositions().empty() && s.transpositionAt(10) == 0 && !s.transposeLaneShown(), "D78 a new document is untransposed, its lane hidden");
        int first = 0, second = 0;
        require(s.addTransposition(16, 3, &first).wasOk() && s.transpositionAt(15.9) == 0 && s.transpositionAt(16) == 3, "D78 an event from its bar");
        int again = 0;
        require(s.addTransposition(16, 5, &again).wasOk() && again == first && s.transpositions().size() == 1 && s.transpositionAt(20) == 5,
                "D78 an event at an existing start replaces its offset");
        require(s.undo() && s.transpositionAt(20) == 3, "D78 adding is one undo step");
        require(s.addTransposition(32, -2, &second).wasOk() && s.transpositions().size() == 2, "D78 a second event");
        auto moved = s.transpositions()[1];
        moved.start = 16;
        require(s.updateTranspositions({ moved }, "Move transposition").wasOk() && s.transpositions().size() == 1 && s.transpositionAt(20) == -2,
                "D78 a moved event landing on another's start replaces it");
        require(s.undo() && s.transpositions().size() == 2, "D78 the move is one undo step");
        require(s.addTransposition(-1, 1).failed() && s.addTransposition(std::numeric_limits<double>::quiet_NaN(), 1).failed(),
                "D78 an event needs a position");
        require(s.nudgeTranspositions({ second }, 1, 0).wasOk() && s.transpositionAt(40) == -1, "D78 the selected event moves up a semitone");
        require(s.nudgeTranspositions({}, -1, 20).wasOk() && s.transpositionAt(20) == 2, "D78 without a selection the event in force moves");
        for (int i = 0; i < 12; ++i) s.nudgeTranspositions({ first }, 1, 0);
        require(s.transpositionAt(20) == 12 && s.nudgeTranspositions({ first }, 1, 0).failed(), "D78 an offset stops at +12");
        require(s.setTempo(90).wasOk() && s.transpositionAt(15.9) == 0 && s.transpositionAt(16) == 12 && near(s.transpositions()[0].start, 16),
                "D78 events keep their bar and beat when the tempo changes");
        require(s.removeTranspositions({ first }).wasOk() && s.transpositions().size() == 1 && s.removeTranspositions({ 99 }).failed(),
                "D78 events are removed");
        require(s.resetTransposition().wasOk() && s.transpositions().empty() && s.resetTransposition().failed(), "D78 reset removes every event");
        require(s.undo() && s.transpositions().size() == 1, "D78 reset is one undo step");
        require(s.resetTransposition().wasOk() && s.nudgeTranspositions({}, 1, 30).wasOk() && s.transpositions().size() == 1
                    && near(s.transpositions()[0].start, 0) && s.transpositionAt(0) == 1,
                "D78 the arrows with no event start one at bar 1");

        // Follow: a track, then a folder around it.
        const auto track = s.trackIdentity(0);
        require(s.followsTransposition(track) && s.transpositionFor(track, 10) == 1, "D78 every track follows by default");
        require(s.setFollowsTransposition({ track }, {}, false).wasOk() && !s.followsTransposition(track) && s.transpositionFor(track, 10) == 0,
                "D78 a track can play as written");
        require(s.undo() && s.followsTransposition(track), "D78 the Follow change is one undo step");
        require(s.createFolder("Percussion", { track }).wasOk(), "D78 a folder around the track");
        const auto folder = s.trackFolder(track);
        require(s.setFollowsTransposition({}, { folder }, false).wasOk() && !s.followsTransposition(track) && s.ownFollowsTransposition(track)
                    && !s.ownFolderFollowsTransposition(folder),
                "D78 a folder that plays as written takes its members with it");
        require(s.setFollowsTransposition({}, { folder }, true).wasOk() && s.followsTransposition(track), "D78 and follows again");
        require(s.setFollowsTransposition({}, {}, true).failed(), "D78 Follow needs a track");

        // What the playback node of each track reads.
        auto& registry = transpose::Registry::instance();
        const auto published = [&](const juce::ValueTree& t)
        {
            auto slot = registry.slotFor(s.resolveTrack(t)->itemID.getRawID());
            return slot->current.load() != nullptr;
        };
        require(published(track), "D78 a following track gets the events");
        require(s.setFollowsTransposition({ track }, {}, false).wasOk() && !published(track), "D78 an excluded track gets nothing");
        require(s.setFollowsTransposition({ track }, {}, true).wasOk() && s.resetTransposition().wasOk() && !published(track),
                "D78 an untransposed project publishes nothing");

        // Notes out of range: a note whose sounding pitch leaves 0-127.
        require(s.addPart(0, 0, 16).wasOk(), "D78 a part");
        auto* clip = [&]() -> te::MidiClip*
        {
            for (auto* item : s.resolveTrack(track)->getClips()) if (auto* m = dynamic_cast<te::MidiClip*>(item)) return m;
            return nullptr;
        }();
        require(clip != nullptr, "D78 the part exists");
        clip->getSequence().addNote(125, te::BeatPosition::fromBeats(1), te::BeatDuration::fromBeats(1), 90, 0, nullptr);
        clip->getSequence().addNote(2, te::BeatPosition::fromBeats(9), te::BeatDuration::fromBeats(1), 90, 0, nullptr);
        require(s.addTransposition(0, 3).wasOk() && s.notesOutOfTranspositionRange(0, 16) == 1, "D78 +3 pushes 125 out of range");
        require(s.addTransposition(8, -3).wasOk() && s.notesOutOfTranspositionRange(0, 16) == 2 && s.notesOutOfTranspositionRange(0, 8) == 1,
                "D78 -3 pushes 2 out too; the count follows the range");
        require(s.setFollowsTransposition({ track }, {}, false).wasOk() && s.notesOutOfTranspositionRange(0, 16) == 0, "D78 excluded tracks never count");
        require(s.setFollowsTransposition({ track }, {}, true).wasOk(), "D78 follows again");

        // A take recorded under the offset is written at played - offset; notes there before stay as they are.
        {
            auto& t = *s.resolveTrack(track);
            s.rememberNotesBeforeTransposedTake(t);
            clip->getSequence().addNote(66, te::BeatPosition::fromBeats(2), te::BeatDuration::fromBeats(1), 90, 0, nullptr); // played under +3
            clip->getSequence().addNote(64, te::BeatPosition::fromBeats(10), te::BeatDuration::fromBeats(1), 90, 0, nullptr); // played under -3
            clip->getSequence().addNote(1, te::BeatPosition::fromBeats(3), te::BeatDuration::fromBeats(1), 90, 0, nullptr); // 1 - 3 < 0
            s.transposeRecordedTake(t);
            std::multiset<int> pitches;
            for (auto* note : clip->getSequence().getNotes()) pitches.insert(note->getNoteNumber());
            require(pitches == std::multiset<int>({ 2, 63, 67, 125 }) && s.droppedTransposedNotes() == 1,
                    "D78 a take is written at played - offset, earlier notes untouched, one note below 0 dropped and counted");
        }

        // Save and reopen: events, Follow flags and the lane's view state; then a damaged file.
        s.setTransposeLaneShown(true);
        s.setTransposeLaneHeight(50);
        s.setTransposeLaneCollapsed(true);
        require(s.setFollowsTransposition({ track }, {}, false).wasOk(), "D78 exclude before saving");
        const auto file = directory.getChildFile("Transposition.composer");
        const auto before = s.transpositions();
        require(s.save(file).wasOk() && s.newComposition().wasOk() && s.transpositions().empty() && !s.transposeLaneShown(),
                "D78 save, then a new document at the defaults");
        require(s.open(file).wasOk() && s.transpositions() == before && !s.followsTransposition(s.trackIdentity(0))
                    && s.transposeLaneShown() && s.transposeLaneHeight() == 50 && s.transposeLaneCollapsed(),
                "D78 events, Follow and the lane's view state survive save and reopen");
        auto list = s.edit->state.getChildWithName("COMPOSERTRANSPOSE");
        list.appendChild(juce::ValueTree("T", { { "id", 40 }, { "start", 64 }, { "semitones", 99 } }), nullptr);
        list.appendChild(juce::ValueTree("T", { { "id", -1 }, { "start", 70 }, { "semitones", 2 } }), nullptr);
        list.appendChild(juce::ValueTree("T", { { "id", 41 }, { "start", -5 }, { "semitones", 2 } }), nullptr);
        require(s.transpositionAt(65) == 12 && s.transpositions().size() == before.size() + 1, "D78 damaged values are clamped or skipped");
        // An older document (no lane) opens untransposed.
        require(s.newComposition().wasOk() && s.transpositions().empty() && s.followsTransposition(s.trackIdentity(0)), "D78 older files open unchanged");
    }

    static void chordNames(const juce::File& directory)
    {
        ProjectSession s(directory.getChildFile("TranspositionChords"));
        ChordLane lane(s, scale);
        require(s.addChord(0, 4, *chord::parse("C")).wasOk() && s.addChord(16, 20, *chord::parse("G7")).wasOk(), "D78 two chords");
        require(s.addTransposition(16, 3).wasOk(), "D78 +3 from beat 16");
        const auto events = s.chords();
        require(lane.nameOf(events[0]) == "C" && lane.nameOf(events[1]) == "Bb7", "D78 a chord shows the name it sounds");
        require(lane.numeralOf(events[1]) == "V7", "D78 its numeral does not change");
        require(lane.soundingScaleName(0) == "C major" && lane.soundingScaleName(20) == "Eb major (C major +3)",
                "D78 the scale row names the sounding scale and the written one");
    }

    static void gestures(const juce::File& directory)
    {
        ProjectSession s(directory.getChildFile("TranspositionLane"));
        TransposeLane lane(s, scale);
        require(lane.totalHeight() == 0, "D78 the lane starts hidden");
        lane.toggleShown();
        lane.setSize(1400, lane.totalHeight());
        lane.setView(320, 0);
        require(lane.totalHeight() == transpose::defaultHeight, "D78 the lane opens at its default height");
        const float rowY = transpose::defaultHeight / 2.0f;
        const auto at = [&](double beat) { return juce::Point<float>(lane.xOf(beat) + 6, rowY); };
        lane.mouseDown(event(lane, at(8)));
        lane.mouseUp(event(lane, at(8)));
        require(s.transpositions().empty(), "D78 the Select tool does not add");
        lane.setTool(TransposeLane::Tool::draw);
        lane.mouseDown(event(lane, juce::Point<float>(lane.xOf(8), rowY)));
        lane.mouseUp(event(lane, juce::Point<float>(lane.xOf(8), rowY)));
        require(s.transpositions().size() == 1 && near(s.transpositions()[0].start, 8) && s.transpositions()[0].semitones == 0
                    && lane.selectedEvents().size() == 1,
                "D78 Draw adds an event carrying the offset in force, selected");
        lane.nudge(3);
        require(s.transpositionAt(8) == 3, "D78 the selected event moves by the arrows");
        lane.setTool(TransposeLane::Tool::select);
        lane.mouseDown(event(lane, at(8)));
        for (int i = 1; i <= 6; ++i) lane.mouseDrag(event(lane, at(8 + 8.0 * i / 6.0)));
        lane.mouseUp(event(lane, at(16)));
        require(s.transpositions().size() == 1 && near(s.transpositions()[0].start, 16) && s.transpositionAt(10) == 0,
                "D78 dragging moves the event on the grid");
        require(s.undo() && near(s.transpositions()[0].start, 8), "D78 a drag is one undo step");
        lane.mouseDoubleClick(event(lane, at(8), 0, 2));
        require(lane.editorOpen(), "D78 a double-click opens the call-out");
        lane.copySelection(false);
        lane.setPlayhead(32);
        lane.pasteAtPlayhead();
        require(s.transpositions().size() == 2 && s.transpositionAt(33) == 3, "D78 copy and paste at the playhead");
        lane.setTool(TransposeLane::Tool::erase);
        lane.mouseDown(event(lane, at(32)));
        lane.mouseUp(event(lane, at(32)));
        require(s.transpositions().size() == 1, "D78 Erase removes the event it crosses");
        lane.toggleCollapsed();
        require(lane.totalHeight() == transpose::collapsedHeight, "D78 the lane collapses");
    }

    static void commands(const juce::File& directory)
    {
        MainComponent main(directory.getChildFile("TranspositionCommands"));
        main.setSize(1240, 864);
        for (const auto id : { command::showTransposeTrack, command::collapseTransposeLane, command::addTranspositionAtPlayhead,
                               command::editTransposition, command::transpositionUp, command::transpositionDown,
                               command::deleteTransposition, command::resetTransposition, command::toggleFollowTransposition,
                               command::toggleRollTransposeRow })
        {
            const auto* entry = main.commands.find(id);
            require(entry != nullptr && entry->description.isNotEmpty() && entry->defaults.isEmpty()
                        && (entry->category == "Transpose" || (id == command::toggleFollowTransposition && entry->category == "Tracks")),
                    "D78 every transposition command is in the registry, described, with no default key");
        }
        require(!main.arrangement.transposeLane().isVisible(), "D78 the lane starts hidden");
        main.commands.invoke(command::addTranspositionAtPlayhead);
        require(main.session.transpositions().size() == 1 && main.session.transposeLaneShown(), "D78 Add at playhead runs and shows the lane");
        main.commands.invoke(command::transpositionUp);
        main.commands.invoke(command::transpositionUp);
        main.commands.invoke(command::transpositionDown);
        require(main.session.transpositionAt(0) == 1, "D78 the arrows run from the registry");
        require(main.commands.enabled(command::resetTransposition) && main.commands.enabled(command::toggleFollowTransposition),
                "D78 Reset and Follow are available");
        const auto track = main.session.selectedTrackIdentity();
        main.commands.invoke(command::toggleFollowTransposition);
        require(!main.session.followsTransposition(track), "D78 Follow toggles the selected track");
        bool listed = false;
        const auto menu = main.arrangement.trackMenu(track); // the iterator holds a reference
        for (juce::PopupMenu::MenuItemIterator it(menu, true); it.next();)
            if (it.getItem().itemID == command::toggleFollowTransposition) listed = !it.getItem().isTicked;
        require(listed, "D78 the track menu lists Follow Global Transposition, unticked while it plays as written");
        main.commands.invoke(command::toggleFollowTransposition);
        require(main.session.followsTransposition(track), "D78 and toggles it back");
        main.commands.invoke(command::showTransposeTrack);
        require(!main.session.transposeLaneShown(), "D78 Show transposition track toggles the lane");

        // The piano roll's Transpose row: shown while the project has a transposition, hidden from the registry,
        // saved with the document.
        main.roll.refresh();
        require(main.session.chordRollView().transposeRow && main.roll.transposeRowExtent() == PianoRoll::transposeRowHeight,
                "D78 the roll shows its Transpose row while the project is transposed");
        const auto before = main.roll.noteTop();
        main.commands.invoke(command::toggleRollTransposeRow);
        require(!main.session.chordRollView().transposeRow && main.roll.noteTop() == before - PianoRoll::transposeRowHeight,
                "D78 hiding it gives its height back to the grid");
        const auto file = directory.getChildFile("TransposeRow.composer");
        require(main.session.save(file).wasOk() && main.session.newComposition().wasOk() && main.session.chordRollView().transposeRow
                    && main.session.open(file).wasOk() && !main.session.chordRollView().transposeRow,
                "D78 the row's state is saved with the document");
        main.commands.invoke(command::toggleRollTransposeRow);
        require(main.session.chordRollView().transposeRow, "D78 and shows again");
        main.session.resetTransposition();
        main.roll.refresh();
        require(main.roll.transposeRowExtent() == 0, "D78 an untransposed project shows no row");
    }
};
}

static void checkTransposition(const juce::File& directory)
{
    composer::TranspositionChecks::model();
    composer::TranspositionChecks::session(directory);
    composer::TranspositionChecks::chordNames(directory);
    composer::TranspositionChecks::gestures(directory);
    composer::TranspositionChecks::commands(directory);
}
