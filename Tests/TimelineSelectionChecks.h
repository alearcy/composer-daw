#pragma once
#include "AudioEditingChecks.h"

namespace composer
{
// D113: the timeline selection in the session model. Every command on a project that holds every kind of timed item,
// one Undo for each once the message loop has run, timecode-locked markers that never move, and refusals that leave
// no history.
struct TimelineSelectionChecks
{
    static bool near(double a, double b, double tolerance = 1.0e-5) { return std::abs(a - b) <= tolerance; }
    static std::vector<PartInfo> partsOn(ProjectSession& session, int track)
    {
        std::vector<PartInfo> result;
        for (const auto& p : session.parts()) if (p.track == track) result.push_back(p);
        std::sort(result.begin(), result.end(), [](const PartInfo& a, const PartInfo& b) { return a.start < b.start; });
        return result;
    }
    static juce::String row(ProjectSession& session, int track)
    {
        juce::StringArray result;
        for (const auto& p : partsOn(session, track)) result.add(juce::String(p.start, 2) + "+" + juce::String(p.length, 2));
        return result.joinIntoString(" ");
    }
    static void expectRow(ProjectSession& session, int track, const juce::String& expected, const char* what)
    {
        const auto found = row(session, track);
        if (found != expected) std::cerr << what << ": expected [" << expected << "] found [" << found << "]\n";
        require(found == expected, what);
    }
    static void settle() { juce::MessageManager::getInstance()->runDispatchLoopUntil(100); }
    static juce::String markerList(ProjectSession& session)
    {
        juce::StringArray result;
        for (const auto& m : session.markers())
            result.add(juce::String(m.start, 1) + (m.range ? "-" + juce::String(m.end, 1) : "") + (m.locked ? "L" : ""));
        return result.joinIntoString(" ");
    }
    static juce::String chordList(ProjectSession& session)
    {
        juce::StringArray result;
        for (const auto& c : session.chords()) result.add(juce::String(c.start, 1) + "-" + juce::String(c.end, 1));
        return result.joinIntoString(" ");
    }
    static juce::String blockList(ProjectSession& session)
    {
        juce::StringArray result;
        for (const auto& b : session.arrangementBlocks()) result.add(juce::String(b.start, 1) + "-" + juce::String(b.end, 1));
        return result.joinIntoString(" ");
    }
    static void expect(const juce::String& found, const juce::String& expected, const char* what)
    {
        if (found != expected) std::cerr << what << ": expected [" << expected << "] found [" << found << "]\n";
        require(found == expected, what);
    }

    static void run(const juce::File& directory)
    {
        directory.createDirectory();
        edits(directory);
        std::cout << "PASS: D113 timeline selection (session)\n";
    }

    // Two visible tracks and a hidden one; markers (one locked to timecode), chords, a scale change, a transposition,
    // a tempo change, a meter change, a block, a loop and automation on both visible tracks.
    struct Project
    {
        ProjectSession session;
        juce::ValueTree first, second, hidden;
        explicit Project(const juce::File& folder) : session(folder) {}
    };
    static std::unique_ptr<Project> build(const juce::File& folder)
    {
        auto project = std::make_unique<Project>(folder);
        auto& session = project->session;
        std::vector<juce::ValueTree> existing;
        for (const auto& p : session.parts()) existing.push_back(p.identity);
        require(session.deleteParts(existing).wasOk() && session.addTrack().wasOk() && session.addTrack().wasOk(), "D113 three tracks");
        project->first = session.trackIdentity(0);
        project->second = session.trackIdentity(1);
        project->hidden = session.trackIdentity(2);
        require(session.addPart(0, 0, 32).wasOk() && session.addPart(1, 8, 8).wasOk() && session.addPart(1, 20, 8).wasOk()
                && session.addPart(2, 4, 20).wasOk(), "D113 parts");
        require(session.setTracksHidden({ project->hidden }, true).wasOk(), "D113 a hidden track");
        int locked = 0;
        require(session.addMarker({}, 14, 14, false).wasOk() && session.addMarker({}, 12, 20, true).wasOk()
                && session.addMarker({}, 15, 15, false, &locked).wasOk() && session.addMarker({}, 22, 22, false).wasOk(), "D113 markers");
        auto lockedMarker = *session.markerById(locked);
        lockedMarker.locked = true;
        require(session.updateMarker(locked, lockedMarker, "Lock marker").wasOk(), "D113 a marker locked to timecode");
        chord::Chord c;
        require(session.addChord(12, 16, c).wasOk() && session.addChord(17, 21, c).wasOk() && session.addScaleChange(16, { 2, chord::Mode {} }).wasOk()
                && session.addTransposition(16, 3).wasOk(), "D113 chords, scale change and transposition");
        require(session.setTempoPoints({ { 0, 120, 1 }, { 24, 60, 1 } }, "Tempo").wasOk() && session.setTimeSignature(24, 3, 4).wasOk(),
                "D113 tempo and meter changes");
        require(session.addArrangementBlock(16, 24, "Verse").wasOk() && session.setLocators(locator::Kind::loop, locator::Range { 12, 20 }).wasOk(),
                "D113 a block and a loop");
        require(session.setAutomationPoints(project->first, "channel/volume", { { 0, 0.5, 0 }, { 24, 0.8, 0 } }, "Volume").wasOk()
                && session.setAutomationPoints(project->second, "channel/volume", { { 0, 0.3, 0 }, { 20, 0.9, 0 } }, "Volume").wasOk(), "D113 automation");
        settle();
        return project;
    }

    static void expectOriginal(Project& project, const char* what)
    {
        auto& s = project.session;
        expectRow(s, 0, "0.00+32.00", what);
        expectRow(s, 1, "8.00+8.00 20.00+8.00", what);
        expectRow(s, 2, "4.00+20.00", what);
        expect(markerList(s), "12.0-20.0 14.0 15.0L 22.0", what);
        expect(chordList(s), "12.0-16.0 17.0-21.0", what);
        expect(blockList(s), "16.0-24.0", what);
        require(s.scaleChanges().size() == 1 && s.transpositions().size() == 1 && s.tempoPoints().size() == 2
                && s.timeSignatures().size() == 2 && near(s.loopLocators()->end, 20), what);
        require(near(s.automationPoints(project.first, "channel/volume").back().beat, 24)
                && near(s.automationPoints(project.second, "channel/volume").back().beat, 20), what);
    }

    static void edits(const juce::File& directory)
    {
        auto project = build(directory.getChildFile("Timeline"));
        auto& s = project->session;
        const auto original = s.undoDescription();

        // ---- The selection ----
        s.selectTimeline(18, 10);
        require(s.timelineSelection() && near(s.timelineSelection()->start, 10) && near(s.timelineSelection()->end, 18)
                && !s.rangeSelection() && s.selectedArrangementParts().empty(), "D113 a timeline selection, either way round");
        s.selectRange({ project->first }, 4, 8);
        require(s.rangeSelection() && !s.timelineSelection(), "D113 a range replaces it");
        s.selectTimeline(10, 18);
        require(s.selectPart(partsOn(s, 0)[0].identity) && !s.timelineSelection(), "D113 selecting a part replaces it");
        s.selectTimeline(10, 18);
        require(s.timelineCrossesNotes() == false, "D113 no notes cross the edges");

        // ---- Copy changes nothing ----
        require(!s.canPasteTimeline() && s.copyTimeline(true).wasOk() && s.canPasteTimeline() && s.undoDescription() == original,
                "D113 Copy changes nothing in the project");
        expectOriginal(*project, "D113 Copy leaves the project as it was");

        // ---- Delete leaves the gap and the conductor ----
        require(s.deleteTimeline(true).wasOk(), "D113 delete");
        expectRow(s, 0, "0.00+10.00 18.00+14.00", "D113 Delete leaves a gap on every track");
        expectRow(s, 1, "8.00+2.00 20.00+8.00", "D113 including a part cut at the edge");
        expectRow(s, 2, "4.00+6.00 18.00+6.00", "D113 and on the hidden track");
        expect(markerList(s), "15.0L 18.0-20.0 22.0", "D113 markers inside go, a range is trimmed, a locked one stays");
        expect(chordList(s), "18.0-21.0", "D113 chords inside go, one crossing the edge is trimmed");
        expect(blockList(s), "18.0-24.0", "D113 a block is trimmed");
        require(s.scaleChanges().size() == 1 && near(s.scaleChanges()[0].start, 16) && s.transpositions().size() == 1
                && s.tempoPoints().size() == 2 && s.timeSignatures().size() == 2 && near(s.loopLocators()->start, 12),
                "D113 scale, transposition, tempo, meter and loop stay");
        require(s.timelineSelection().has_value(), "D113 the selection stays after Delete");
        settle();
        require(s.undo() && s.undoDescription() == original, "D113 Delete is one undo step");
        expectOriginal(*project, "D113 undo restores everything");

        // ---- Delete and close gap removes the time ----
        require(s.deleteTimelineAndCloseGap(true).wasOk(), "D113 delete and close gap");
        expectRow(s, 0, "0.00+10.00 10.00+14.00", "D113 the later material moves earlier on every track");
        expectRow(s, 1, "8.00+2.00 12.00+8.00", "D113 the second track");
        expect(markerList(s), "10.0-12.0 14.0 15.0L", "D113 markers move, the locked one never does");
        expect(chordList(s), "10.0-13.0", "D113 chords move");
        expect(blockList(s), "10.0-16.0", "D113 blocks move");
        require(near(s.tempoPoints().back().beat, 16) && near(s.timeSignatures().back().startBeat, 16), "D113 tempo and meter move");
        require(near(s.scaleChanges()[0].start, 10) && near(s.transpositions()[0].start, 10), "D113 scale and transposition move to the junction");
        require(near(s.loopLocators()->start, 10) && near(s.loopLocators()->end, 12), "D113 the loop follows");
        require(near(s.automationPoints(project->first, "channel/volume").back().beat, 16)
                && near(s.automationPoints(project->second, "channel/volume").back().beat, 12), "D113 automation follows");
        require(!s.timelineSelection(), "D113 the selection is gone with its time");
        settle();
        require(s.undo() && s.undoDescription() == original, "D113 one undo step");
        expectOriginal(*project, "D113 undo restores the closed gap");

        // ---- Split ----
        s.selectTimeline(10, 18);
        require(s.splitTimeline(true).wasOk(), "D113 split");
        expectRow(s, 0, "0.00+10.00 10.00+8.00 18.00+14.00", "D113 Split cuts every track at both edges");
        expectRow(s, 2, "4.00+6.00 10.00+8.00 18.00+6.00", "D113 the hidden one too");
        settle();
        require(s.undo(), "D113 undo the split");
        expectOriginal(*project, "D113 undo restores the split");

        // ---- Duplicate ----
        s.selectTimeline(10, 18);
        require(s.duplicateTimeline(true).wasOk(), "D113 duplicate");
        expectRow(s, 0, "0.00+10.00 10.00+8.00 18.00+8.00 26.00+14.00", "D113 the copy sits right after the selection");
        expectRow(s, 1, "8.00+2.00 10.00+6.00 18.00+6.00 28.00+8.00", "D113 on every track");
        expectRow(s, 2, "4.00+6.00 10.00+8.00 18.00+8.00 26.00+6.00", "D113 and the hidden one");
        expect(markerList(s), "12.0-18.0 14.0 15.0L 20.0-26.0 22.0 26.0-28.0 30.0", "D113 markers are split around the insert and copied");
        expect(chordList(s), "12.0-16.0 17.0-18.0 20.0-24.0 25.0-26.0 26.0-29.0", "D113 chords too");
        expect(blockList(s), "16.0-18.0 24.0-26.0 26.0-32.0", "D113 a block straddling the insert is split around it");
        require(near(s.tempoPoints().back().beat, 32) && near(s.timeSignatures().back().startBeat, 32), "D113 tempo and meter move");
        require(near(s.loopLocators()->start, 12) && near(s.loopLocators()->end, 28), "D113 the loop stretches");
        require(near(s.automationPoints(project->first, "channel/volume").back().beat, 32), "D113 automation moves");
        require(s.timelineSelection() && near(s.timelineSelection()->start, 18) && near(s.timelineSelection()->end, 26), "D113 the copy is selected");
        require(s.transpositions().size() >= 2 && transpose::offsetAt(s.transpositions(), 17) == 3 && transpose::offsetAt(s.transpositions(), 20) == 0
                && transpose::offsetAt(s.transpositions(), 25) == 3 && transpose::offsetAt(s.transpositions(), 27) == 3, "D113 transposition inside and after the copy");
        settle();
        require(s.undo() && s.undoDescription() == original, "D113 Duplicate is one undo step");
        expectOriginal(*project, "D113 undo restores the duplicate");

        // ---- Paste inserts ----
        s.selectTimeline(10, 18);
        require(s.copyTimeline(true).wasOk(), "D113 copy again");
        const auto history = s.undoDescription();
        require(s.pasteTimeline(30, true).wasOk(), "D113 paste");
        expectRow(s, 0, "0.00+30.00 30.00+8.00 38.00+2.00", "D113 Paste inserts the copy and moves what follows");
        expectRow(s, 1, "8.00+8.00 20.00+8.00 30.00+6.00", "D113 parts return to their tracks");
        expect(markerList(s), "12.0-20.0 14.0 15.0L 22.0 32.0-38.0 34.0", "D113 markers are copied");
        settle();
        require(s.undo() && s.undoDescription() == history, "D113 Paste is one undo step");
        expectOriginal(*project, "D113 undo restores the paste");

        // ---- Paste inside material moves nothing out of order ----
        require(s.pasteTimeline(4, true).wasOk(), "D113 paste inside a part");
        expectRow(s, 0, "0.00+4.00 4.00+8.00 12.00+28.00", "D113 the part is split where the time is inserted");
        settle();
        require(s.undo(), "D113 undo");
        expectOriginal(*project, "D113 undo restores");

        // ---- Refusals leave no history ----
        require(s.deleteTrack(project->hidden).wasOk(), "D113 remove a track");
        settle();
        const auto before = s.undoDescription();
        require(s.pasteTimeline(30, true).failed() && s.undoDescription() == before, "D113 a copy from a track that no longer exists is refused");
        s.clearRange();
        require(s.deleteTimeline(true).failed() && s.undoDescription() == before, "D113 nothing selected, nothing deleted");
    }
};
}
