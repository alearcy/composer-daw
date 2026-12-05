#pragma once
#include "AudioEditingChecks.h"

namespace composer
{
// D112: range selection in the session model. The automation time map; Delete, Copy, Cut and Paste on MIDI,
// audio and mixed ranges; close gap and Duplicate on the range tracks only; one undo per command once Tracktion's
// deferred work has run; refusals leaving no history.
struct RangeSelectionChecks
{
    static bool near(double a, double b, double tolerance = 1.0e-5) { return std::abs(a - b) <= tolerance; }
    static std::vector<PartInfo> partsOn(ProjectSession& session, int track)
    {
        std::vector<PartInfo> result;
        for (const auto& p : session.parts()) if (p.track == track) result.push_back(p);
        std::sort(result.begin(), result.end(), [](const PartInfo& a, const PartInfo& b) { return a.start < b.start; });
        return result;
    }
    // "start+length" of every part on a track, to compare a whole row at once.
    static juce::String row(ProjectSession& session, int track)
    {
        juce::StringArray result;
        for (const auto& p : partsOn(session, track))
            result.add(juce::String(p.start, 2) + "+" + juce::String(p.length, 2));
        return result.joinIntoString(" ");
    }
    static void expectRow(ProjectSession& session, int track, const juce::String& expected, const char* what)
    {
        const auto found = row(session, track);
        if (found != expected) std::cerr << what << ": expected [" << expected << "] found [" << found << "]\n";
        require(found == expected, what);
    }

    static void run(const juce::File& directory)
    {
        directory.createDirectory();
        automationTime();
        midi(directory);
        audio(directory);
        rangeTracks(directory);
        undoAfterSort(directory);
        undoWithUnopenableAra(directory);
        tab(directory);
        std::cout << "PASS: D112 range selection (session)\n";
    }

    static void automationTime()
    {
        const range::TimeEdit cut { 4, 4, false };
        const std::vector<range::CurvePoint> points { { 0, 0.2f, 0 }, { 6, 0.8f, 0 }, { 12, 0.4f, 0 } };
        const auto valueAt = [](double beat) { return beat <= 6 ? 0.2f + static_cast<float>(beat) * 0.1f : 0.8f - static_cast<float>(beat - 6) / 15.0f; };
        const auto curve = range::curve(points, valueAt, cut);
        require(curve.size() == 4 && near(curve[1].beat, 4) && near(curve[1].value, 0.6) && near(curve[2].beat, 4)
                && near(curve[2].value, valueAt(8)) && near(curve[3].beat, 8), "D112 automation keeps its shape around removed time");
    }

    static void midi(const juce::File& directory)
    {
        ProjectSession session(directory.getChildFile("RangeMidi"));
        std::vector<juce::ValueTree> existing;
        for (const auto& p : session.parts()) existing.push_back(p.identity);
        require(session.deleteParts(existing).wasOk(), "D112 an empty arrangement");
        require(session.addTrack().wasOk() && session.addTrack().wasOk(), "D112 three MIDI tracks");
        const auto first = session.trackIdentity(0), second = session.trackIdentity(1), third = session.trackIdentity(2);
        require(session.addPart(0, 0, 16).wasOk(), "D112 a part on the first track");
        std::vector<juce::ValueTree> notes;
        require(session.addNotes({ { 1, 1, 60, 80 }, { 3, 2, 62, 80 }, { 5, 1, 64, 80 }, { 12, 1, 65, 80 } }, notes).wasOk(), "D112 notes");
        require(session.addPart(1, 6, 8).wasOk(), "D112 a part on the second track");

        session.selectRange({ first, second }, 8, 4);
        auto selection = session.rangeSelection();
        require(selection && near(selection->start, 4) && near(selection->end, 8) && selection->tracks.size() == 2, "D112 a range, either way round");
        require(session.selectedArrangementParts().empty(), "D112 a range replaces the part selection");
        require(session.rangeCrossesNotes(), "D112 a note crosses the left edge");

        const auto before = session.undoDescription();
        require(session.deleteRange(true).wasOk(), "D112 delete the range");
        expectRow(session, 0, "0.00+4.00 8.00+8.00", "D112 delete leaves a gap on the first track");
        expectRow(session, 1, "8.00+6.00", "D112 delete cuts the part that starts inside");
        require(session.rangeSelection() && near(session.rangeSelection()->end, 8), "D112 the range stays after Delete");
        require(session.undo(), "D112 undo");
        expectRow(session, 0, "0.00+16.00", "D112 one undo restores the first track");
        expectRow(session, 1, "6.00+8.00", "D112 and the second");
        require(session.undoDescription() == before, "D112 Delete was one undo step");

        // ---- Copy and paste ----
        require(!session.canPasteRange(), "D112 nothing to paste yet");
        const auto untouched = session.undoDescription();
        require(session.copyRange(true).wasOk() && session.canPasteRange() && session.undoDescription() == untouched
                && partsOn(session, 0).size() == 1, "D112 Copy changes nothing in the project");
        require(session.pasteRange({ third }, 20, true).failed() && session.undoDescription() == untouched,
                "D112 a paste without enough tracks is refused and leaves no history");
        require(session.pasteRange({ second, third }, 20, true).wasOk(), "D112 paste from the second track down");
        expectRow(session, 1, "6.00+8.00 20.00+4.00", "D112 the first row of the copy");
        expectRow(session, 2, "22.00+2.00", "D112 the second row keeps its offset");
        {
            std::vector<double> starts;
            for (const auto& n : session.notes(partsOn(session, 1)[1].identity)) starts.push_back(n.value.start);
            std::sort(starts.begin(), starts.end());
            require(starts.size() == 2 && near(starts[0], 0) && near(starts[1], 1), "D112 the pasted piece holds the range's notes");
        }
        require(session.undo(), "D112 undo the paste");
        expectRow(session, 1, "6.00+8.00", "D112 one undo removes the paste");
        expectRow(session, 2, "", "D112 on every track");

        // Paste replaces what it covers and moves nothing.
        require(session.pasteRange({ first, second }, 10, true).wasOk(), "D112 paste over material");
        expectRow(session, 0, "0.00+10.00 10.00+4.00 14.00+2.00", "D112 the paste replaces the covered stretch");
        require(session.undo(), "D112 undo");

        // ---- Split ----
        session.selectRange({ first }, 4, 8);
        require(session.splitRange(true).wasOk(), "D112 split at both edges");
        expectRow(session, 0, "0.00+4.00 4.00+4.00 8.00+8.00", "D112 three pieces");
        require(session.undo(), "D112 undo the split");
        session.selectRange({ first }, 5, 5);
        require(session.rangeSelection()->cursor() && session.deleteRange(true).failed(), "D112 a cursor deletes nothing");
        require(session.splitRange(true).wasOk(), "D112 split at the cursor");
        expectRow(session, 0, "0.00+5.00 5.00+11.00", "D112 two pieces");
        require(session.undo(), "D112 undo");

        require(session.selectPart(partsOn(session, 0)[0].identity) && !session.rangeSelection(), "D112 selecting a part clears the range");
    }

    static void audio(const juce::File& directory)
    {
        const auto sources = directory.getChildFile("Sources");
        sources.createDirectory();
        const auto wave = AudioEditingChecks::writeWave(sources.getChildFile("Range.wav"), 48000, 2, 8.0);
        ProjectSession session(directory.getChildFile("RangeAudio"));
        require(session.newComposition().wasOk() && session.addAudioTrack().wasOk(), "D112 audio fixture");
        const auto track = session.selectedTrackIdentity();
        require(session.importAudio({ wave }, track, 0.0).wasOk(), "D112 import");
        AudioEditingChecks::finish(session);
        int index = 0;
        while (session.trackIdentity(index) != track) ++index;
        const auto second = session.beatAtSeconds(1.0);
        require(partsOn(session, index).size() == 1, "D112 one audio part");
        const auto view = [&](size_t i) { return *session.audioPart(partsOn(session, index)[i].identity); };

        session.selectRange({ track }, 2 * second, 4 * second);
        require(!session.rangeCrossesNotes(), "D112 audio asks no notes question");
        require(session.copyRange(true).wasOk() && session.deleteRange(true).wasOk(), "D112 cut an audio range");
        require(partsOn(session, index).size() == 2 && near(view(0).lengthSeconds, 2) && near(view(1).startSeconds, 4)
                && near(view(1).offsetSeconds, 4), "D112 the audio pieces play the same file times");
        require(session.pasteRange({ track }, 10 * second, true).wasOk(), "D112 paste audio");
        require(partsOn(session, index).size() == 3 && near(view(2).startSeconds, 10) && near(view(2).lengthSeconds, 2)
                && near(view(2).offsetSeconds, 2), "D112 the pasted audio is the range's window");
        require(session.undo() && session.undo() && partsOn(session, index).size() == 1 && near(view(0).lengthSeconds, 8),
                "D112 one undo for each command");

        session.selectRange({ track }, 2 * second, 4 * second);
        require(session.duplicateRange(true).wasOk(), "D112 duplicate audio");
        require(partsOn(session, index).size() == 4 && near(view(2).startSeconds, 4) && near(view(2).offsetSeconds, 2)
                && near(view(3).startSeconds, 6) && near(view(3).offsetSeconds, 4), "D112 Duplicate inserts the copy and moves the rest");
        require(near(session.rangeSelection()->start, 4 * second) && near(session.rangeSelection()->end, 6 * second), "D112 the copy is selected");
        require(session.undo() && partsOn(session, index).size() == 1, "D112 Duplicate is one undo step");

        // A MIDI window cannot go onto an audio track.
        std::vector<juce::ValueTree> midiParts;
        for (const auto& p : session.parts()) if (!p.audio) midiParts.push_back(p.identity);
        require(session.deleteParts(midiParts).wasOk() && session.addPart(0, 0, 8).wasOk(), "D112 a MIDI part");
        session.selectRange({ session.trackIdentity(0) }, 0, 4);
        require(session.copyRange(true).wasOk(), "D112 copy MIDI");
        const auto history = session.undoDescription();
        require(session.pasteRange({ track }, 20, true).failed() && session.undoDescription() == history, "D112 MIDI onto audio is refused");

        // ---- Mixed MIDI and audio ----
        session.selectRange({ session.trackIdentity(0), track }, 2, 6);
        require(session.copyRange(true).wasOk() && session.deleteRange(true).wasOk(), "D112 cut a mixed range");
        require(partsOn(session, 0).size() == 2 && partsOn(session, index).size() == 2, "D112 both rows are cut");
        require(session.undo() && partsOn(session, 0).size() == 1 && partsOn(session, index).size() == 1, "D112 one undo restores both");
        require(session.pasteRange({ session.trackIdentity(0), track }, 20, true).wasOk() && partsOn(session, 0).size() == 2
                && partsOn(session, index).size() == 2, "D112 a mixed copy pastes");
        require(session.undo() && partsOn(session, 0).size() == 1 && partsOn(session, index).size() == 1, "D112 in one undo step");
    }

    // A 100 Hz sine whose crossings fall every 240 samples at 48 kHz, or two bursts of it over silence.
    static juce::File writeSine(const juce::File& file, double seconds, const std::vector<double>& bursts)
    {
        constexpr double rate = 48000;
        file.deleteFile();
        juce::AudioBuffer<float> audio(1, static_cast<int>(rate * seconds));
        audio.clear();
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            const auto t = i / rate;
            const bool sounding = bursts.empty() || std::any_of(bursts.begin(), bursts.end(), [t](double b) { return t >= b && t < b + 0.2; });
            if (sounding) audio.setSample(0, i, static_cast<float>(0.5 * std::sin((i + 0.25) * juce::MathConstants<double>::twoPi / 480.0)));
        }
        std::unique_ptr<juce::OutputStream> stream(file.createOutputStream().release());
        auto writer = juce::WavAudioFormat().createWriterFor(stream, juce::AudioFormatWriterOptions().withSampleRate(rate).withNumChannels(1).withBitsPerSample(24));
        require(writer != nullptr && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()), "D112 sine fixture");
        return file;
    }
    static void tab(const juce::File& directory)
    {
        using Target = range::Target;
        const auto sources = directory.getChildFile("TabSources");
        sources.createDirectory();
        ProjectSession session(directory.getChildFile("RangeTab"));
        require(session.newComposition().wasOk(), "D112 tab fixture");
        const auto audioTrack = [&](const juce::File& file)
        {
            require(session.addAudioTrack().wasOk(), "D112 an audio track");
            const auto track = session.selectedTrackIdentity();
            require(session.importAudio({ file }, track, 0.0).wasOk(), "D112 import");
            AudioEditingChecks::finish(session);
            return track;
        };
        const auto sine = audioTrack(writeSine(sources.getChildFile("Sine.wav"), 2.0, {}));
        const auto sample = [&](double beat) { return static_cast<juce::int64>(std::llround(session.secondsAtBeat(beat) * 48000.0)); };
        const auto cursor = [&] { return sample(session.rangeSelection()->start); };
        session.selectRange({ sine }, 0, 0);
        require(session.moveRangeCursor(true, false, Target::zeroCrossing) && cursor() == 240, "D112 Tab finds the first zero crossing");
        require(session.moveRangeCursor(true, false, Target::zeroCrossing) && cursor() == 480, "D112 and the next");
        require(session.moveRangeCursor(false, false, Target::zeroCrossing) && cursor() == 240, "D112 Shift+Tab goes back");
        require(session.moveRangeCursor(true, true, Target::zeroCrossing) && session.rangeSelection()->tracks.size() == 1
                && cursor() == 240 && sample(session.rangeSelection()->end) == 480, "D112 Option+Tab extends forward");
        require(session.moveRangeCursor(false, true, Target::zeroCrossing) && cursor() == 0 && sample(session.rangeSelection()->end) == 480,
                "D112 Option+Shift+Tab extends back, to the part edge");
        require(!session.moveRangeCursor(false, true, Target::zeroCrossing), "D112 nothing before the start");

        const auto hits = audioTrack(writeSine(sources.getChildFile("Hits.wav"), 4.0, { 1.0, 3.0 }));
        const auto near_ = [&](double seconds) { return std::abs(cursor() / 48000.0 - seconds) < 0.015 && cursor() % 240 == 0; };
        session.selectRange({ hits }, 0, 0);
        require(session.moveRangeCursor(true, false, Target::transient) && near_(1.0), "D112 transient mode lands on the first attack");
        require(session.moveRangeCursor(true, false, Target::transient) && near_(3.0), "D112 then the second");
        require(session.moveRangeCursor(true, false, Target::transient) && std::abs(cursor() / 48000.0 - 4.0) < 0.025,
                "D112 then the part edge");
        require(session.moveRangeCursor(false, false, Target::transient) && near_(3.0), "D112 and back");

        std::vector<juce::ValueTree> existing;
        for (const auto& p : session.parts()) if (!p.audio) existing.push_back(p.identity);
        require(session.deleteParts(existing).wasOk() && session.addPart(0, 4, 8).wasOk(), "D112 a MIDI part");
        std::vector<juce::ValueTree> added;
        require(session.addNotes({ { 1, 1, 60, 80 }, { 3, 2, 62, 80 } }, added).wasOk(), "D112 notes");
        session.selectRange({ session.trackIdentity(0) }, 0, 0);
        for (const auto expected : { 4.0, 5.0, 6.0, 7.0, 9.0, 12.0 })
            require(session.moveRangeCursor(true, false, Target::zeroCrossing) && near(session.rangeSelection()->start, expected),
                    "D112 on MIDI Tab visits note starts, note ends and part edges");
        require(!session.moveRangeCursor(true, false, Target::transient), "D112 nothing beyond the last edge");
    }

    static void rangeTracks(const juce::File& directory)
    {
        ProjectSession session(directory.getChildFile("RangeTime"));
        std::vector<juce::ValueTree> existing;
        for (const auto& p : session.parts()) existing.push_back(p.identity);
        require(session.deleteParts(existing).wasOk() && session.addTrack().wasOk(), "D112 two tracks");
        const auto first = session.trackIdentity(0), second = session.trackIdentity(1);
        require(session.addPart(0, 0, 32).wasOk() && session.addPart(1, 8, 8).wasOk(), "D112 two parts");
        const juce::String volume { "channel/volume" };
        require(session.setAutomationPoints(first, volume, { { 0, 0.5, 0 }, { 24, 0.8, 0 } }, "Volume").wasOk()
                && session.setAutomationPoints(second, volume, { { 0, 0.3, 0 }, { 20, 0.9, 0 } }, "Volume").wasOk(), "D112 automation");
        require(session.addMarker({}, 20, 20, false).wasOk(), "D112 a marker");
        chord::Chord c;
        require(session.addChord(12, 16, c).wasOk() && session.addScaleChange(16, { 2, chord::Mode {} }).wasOk()
                && session.addTransposition(16, 3).wasOk(), "D112 chord, scale and transposition");
        require(session.setTempoPoints({ { 0, 120, 1 }, { 24, 60, 1 } }, "Tempo").wasOk() && session.setTimeSignature(24, 3, 4).wasOk(),
                "D112 tempo and meter changes");
        require(session.addArrangementBlock(16, 24, "Verse").wasOk() && session.setLocators(locator::Kind::loop, locator::Range { 12, 20 }).wasOk(),
                "D112 a block and a loop");

        const auto conductorStays = [&](const char* what)
        {
            require(near(session.markers().at(0).start, 20) && near(session.chords().at(0).start, 12)
                    && near(session.scaleChanges().at(0).start, 16) && near(session.transpositions().at(0).start, 16)
                    && near(session.tempoPoints().back().beat, 24) && near(session.timeSignatures().back().startBeat, 24)
                    && near(session.arrangementBlocks().at(0).start, 16) && near(session.loopLocators()->start, 12), what);
        };
        const auto curveEnd = [&](const juce::ValueTree& track) { return session.automationPoints(track, volume).back().beat; };
        const auto history = session.undoDescription();

        session.selectRange({ first }, 4, 4);
        require(session.deleteRangeAndCloseGap(true).failed() && session.undoDescription() == history, "D112 a cursor closes nothing");

        session.selectRange({ second }, 8, 12);
        require(session.deleteRangeAndCloseGap(true).wasOk(), "D112 delete and close gap");
        conductorStays("D112 close gap leaves the conductor and the loop");
        expectRow(session, 0, "0.00+32.00", "D112 and every track outside the range");
        expectRow(session, 1, "8.00+4.00", "D112 the range track closes up");
        require(near(curveEnd(first), 24) && near(curveEnd(second), 16), "D112 only the range track's automation moves");
        require(session.rangeSelection() && session.rangeSelection()->cursor(), "D112 a cursor is left");
        require(session.undo() && session.undoDescription() == history, "D112 one undo step");
        expectRow(session, 1, "8.00+8.00", "D112 undo restores the part");
        require(near(curveEnd(second), 20), "D112 and the automation");

        session.selectRange({ second }, 8, 12);
        require(session.duplicateRange(true).wasOk(), "D112 duplicate");
        conductorStays("D112 Duplicate leaves the conductor and the loop");
        expectRow(session, 0, "0.00+32.00", "D112 and every track outside the range");
        expectRow(session, 1, "8.00+4.00 12.00+4.00 16.00+4.00", "D112 the copy sits in the inserted time");
        require(near(curveEnd(first), 24) && near(curveEnd(second), 24), "D112 only the range track's automation moves");
        require(session.undo(), "D112 undo");
        expectRow(session, 1, "8.00+8.00", "D112 one undo restores");

        session.selectRange({ first, second }, 8, 12);
        require(session.deleteRangeAndCloseGap(true).wasOk(), "D112 close a gap on two tracks");
        conductorStays("D112 even with every track selected");
        expectRow(session, 0, "0.00+8.00 8.00+20.00", "D112 the first track closes up");
        expectRow(session, 1, "8.00+4.00", "D112 and the second");
        require(near(curveEnd(first), 20) && near(curveEnd(second), 16), "D112 with their automation");
        require(session.undo(), "D112 undo");
        expectRow(session, 0, "0.00+32.00", "D112 one step for both");
    }

    // Tracktion reorders a track's clips on a later message-loop turn; that must not become a step of its own.
    static void undoAfterSort(const juce::File& directory)
    {
        ProjectSession session(directory.getChildFile("RangeUndo"));
        std::vector<juce::ValueTree> existing;
        for (const auto& p : session.parts()) existing.push_back(p.identity);
        require(session.deleteParts(existing).wasOk() && session.addPart(0, 0, 16).wasOk() && session.addPart(0, 20, 4).wasOk(),
                "D112 two parts on one track");
        const auto track = session.trackIdentity(0);
        const auto settle = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil(100); };
        settle();
        const auto history = session.undoDescription();
        const auto untouched = row(session, 0);
        const std::vector<std::pair<const char*, std::function<juce::Result()>>> edits {
            { "D112 undo Delete", [&] { return session.deleteRange(true); } },
            { "D112 undo Split", [&] { return session.splitRange(true); } },
            { "D112 undo Duplicate", [&] { return session.duplicateRange(true); } },
            { "D112 undo close gap", [&] { return session.deleteRangeAndCloseGap(true); } },
            { "D112 undo Paste", [&] { if (auto r = session.copyRange(true); r.failed()) return r; return session.pasteRange({ track }, 2, true); } },
        };
        for (const auto& [what, edit] : edits)
        {
            session.selectRange({ track }, 4, 8);
            require(edit().wasOk() && row(session, 0) != untouched, what);
            settle();
            require(session.undo(), what);
            settle();
            expectRow(session, 0, untouched, what);
            require(session.undoDescription() == history, what);
        }
    }

    // D87: a dormant part whose ARA plugin does not open is retried by every edit and undo, which must change nothing else.
    static void undoWithUnopenableAra(const juce::File& directory)
    {
        const auto sources = directory.getChildFile("AraSources");
        sources.createDirectory();
        const auto wave = AudioEditingChecks::writeWave(sources.getChildFile("Voice.wav"), 48000, 2, 8.0);
        ProjectSession session(directory.getChildFile("RangeAra"));
        require(session.newComposition().wasOk() && session.addAudioTrack().wasOk(), "D112 ARA fixture");
        const auto track = session.selectedTrackIdentity();
        require(session.importAudio({ wave }, track, 0.0).wasOk(), "D112 ARA import");
        AudioEditingChecks::finish(session);
        int index = 0;
        while (session.trackIdentity(index) != track) ++index;
        juce::PluginDescription missing;
        missing.name = "Unopenable ARA";
        missing.pluginFormatName = "VST3";
        missing.fileOrIdentifier = directory.getChildFile("Unopenable.vst3").getFullPathName();
        missing.uniqueId = missing.deprecatedUid = 112;
        missing.hasARAExtension = true;
        auto& known = tracktion::Engine::getEngines()[0]->getPluginManager().knownPluginList;
        known.addType(missing);
        auto* part = session.findAudioPart(partsOn(session, index)[0].identity);
        part->araPluginDescription = missing;
        part->state.setProperty("composerAraDormant", true, nullptr);
        const auto settle = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil(100); };
        settle();
        session.edit->getTransport().ensureContextAllocated();
        const auto untouched = row(session, index);
        // A dead proxy kept after the failed setup makes dropping it stop playback, which in the app also writes
        // the loaded plugins' state into the history, where Undo took that instead of the edit.
        session.play();
        settle();
        require(session.isPlaying(), "D112 playing beside the ARA part");
        session.selectRange({ track }, session.beatAtSeconds(2.0), session.beatAtSeconds(4.0));
        require(session.deleteRange(true).wasOk(), "D112 delete beside an ARA plugin that does not open");
        require(session.isPlaying(), "D112 the failed ARA setup leaves playback alone");
        session.stop();
        require(session.undo(), "D112 undo");
        expectRow(session, index, untouched, "D112 one undo restores the part");
        known.removeType(missing);
    }
};
}
