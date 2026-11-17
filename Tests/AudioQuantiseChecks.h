#pragma once
#include "StretchChecks.h"
#include "AudioQuantise.h"

namespace composer
{
// D73: audio quantise in the session model. Detection (sample-exact on clean attacks), hand edits that survive a
// new detection, Warp quantize (markers, edges kept, the warped copy rendered and played, one undo step, Reset
// warp, save and reopen, a missing copy rendered again), Slice (pieces on the grid, crossfades, a gap closed by
// a stretch), a phase-coherent group, the preview. The rendered checks are TransportTests --audio-quantise.
struct AudioQuantiseChecks
{
    static constexpr double rate = 48000;
    static bool near(double a, double b, double tolerance = 1.0e-6) { return std::abs(a - b) <= tolerance; }
    static juce::File writeBursts(const juce::File& file, double seconds, const std::vector<double>& onsets, const std::vector<float>& levels = {})
    {
        file.deleteFile();
        juce::AudioBuffer<float> audio(2, static_cast<int>(rate * seconds));
        audio.clear();
        for (size_t k = 0; k < onsets.size(); ++k)
        {
            const auto first = static_cast<int>(std::llround(onsets[k] * rate));
            const auto level = k < levels.size() ? levels[k] : 0.8f;
            for (int i = 0; i < static_cast<int>(rate * 0.03) && first + i < audio.getNumSamples(); ++i)
            {
                const auto v = level * static_cast<float>(std::exp(-i / (rate * 0.006)) * std::sin(juce::MathConstants<double>::twoPi * 1000.0 * i / rate));
                for (int c = 0; c < 2; ++c) audio.setSample(c, first + i, v);
            }
        }
        juce::WavAudioFormat format;
        std::unique_ptr<juce::OutputStream> stream(file.createOutputStream().release());
        auto writer = format.createWriterFor(stream, juce::AudioFormatWriterOptions().withSampleRate(rate).withNumChannels(2)
            .withBitsPerSample(32).withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
        require(writer != nullptr && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()), "D73 bursts written");
        return file;
    }
    static void pumpUntil(const std::function<bool()>& done, const char* what)
    {
        const auto until = juce::Time::getMillisecondCounterHiRes() + 30000;
        while (!done() && juce::Time::getMillisecondCounterHiRes() < until)
            juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
        require(done(), what);
    }
    static void detect(ProjectSession& session, const juce::ValueTree& part)
    {
        require(session.detectTransients({ part }).wasOk(), "D73 detection starts");
        pumpUntil([&] { return !session.detectingTransients(part); }, "D73 detection finishes");
    }
    static std::vector<double> seconds(ProjectSession& session, const juce::ValueTree& part)
    {
        std::vector<double> result;
        for (const auto& t : session.transients(part)) result.push_back(t.seconds);
        return result;
    }
    static juce::ValueTree importBursts(ProjectSession& session, const juce::File& file)
    {
        require(session.importAudio({ file }, session.selectedTrackIdentity(), 0.0).wasOk(), "D73 import");
        AudioEditingChecks::finish(session);
        return AudioEditingChecks::audioParts(session).back().identity;
    }
    static ProjectSession::AudioQuantiseRequest eighths(std::vector<juce::ValueTree> parts, bool slice)
    {
        ProjectSession::AudioQuantiseRequest request;
        request.parts = std::move(parts);
        request.slice = slice;
        request.settings.value = 8; // at 120 bpm an eighth is 0.25 s
        return request;
    }

    static void run(const juce::File& directory)
    {
        directory.createDirectory();
        const auto sources = directory.getChildFile("QuantiseSources");
        sources.createDirectory();
        const auto bursts = writeBursts(sources.getChildFile("Taiko.wav"), 2.5, { 0.53, 1.02, 1.47 });
        ProjectSession session(directory.getChildFile("Quantise"));
        require(session.newComposition().wasOk() && session.setTempo(120).wasOk() && session.addAudioTrack().wasOk(), "D73 fixture");
        const auto part = importBursts(session, bursts);

        // ---- Detection and hand edits ----
        require(session.transients(part).empty() && near(session.transientThreshold(part), audioQuantise::defaultThresholdDb), "D73 no transients before detection");
        detect(session, part);
        const auto found = seconds(session, part);
        require(found.size() == 3 && near(found[0], 0.53, 1.5 / rate) && near(found[1], 1.02, 1.5 / rate) && near(found[2], 1.47, 1.5 / rate),
                "D73 three attacks detected within one sample");
        require(session.addTransient(part, 2.0).wasOk() && session.transients(part).size() == 4 && session.transients(part).back().hand,
                "D73 a hand-placed transient");
        require(session.removeTransients(part, { 1.02 }).wasOk() && session.transients(part).size() == 3, "D73 a detected transient removed");
        detect(session, part);
        auto now = seconds(session, part);
        require(now.size() == 3 && near(now[2], 2.0) && std::none_of(now.begin(), now.end(), [](double s) { return std::abs(s - 1.02) < 0.002; }),
                "D73 hand edits survive a new detection");
        require(session.moveTransient(part, 2.0, 2.1).wasOk() && near(seconds(session, part).back(), 2.1), "D73 a transient moved");
        require(session.undo() && session.undo() && seconds(session, part).size() == 4, "D73 undo restores the moved and removed transients");
        require(session.removeTransients(part, { 2.0 }).wasOk() && seconds(session, part).size() == 3, "D73 the hand transient goes");

        // ---- Warp quantize ----
        int moved = 0;
        const auto before = *session.audioPart(part);
        require(session.runAudioQuantise(eighths({ part }, false), moved).wasOk() && moved == 3, "D73 Warp moves three attacks");
        require(session.isWarped(part) && session.canResetWarp({ part }), "D73 the part is warped");
        const auto markers = session.warpMarkers(part);
        require(std::any_of(markers.begin(), markers.end(), [](const audioQuantise::Marker& m) { return near(m.source, 0.53, 1.5 / rate) && near(m.warp, 0.5); }),
                "D73 a marker sends 0.53 s to 0.5 s");
        require(near(session.partSecondsOf(part, found[0]), 0.5, 1.0e-9) && near(session.partSecondsOf(part, found[2]), 1.5, 1.0e-9),
                "D73 the attacks play on the grid");
        {
            const auto v = *session.audioPart(part);
            require(near(v.startSeconds, before.startSeconds) && near(v.lengthSeconds, before.lengthSeconds) && v.warped, "D73 the part's edges stay");
        }
        {
            // Composer, 2026-11-15: no silence while a copy is rendered — the previous audio keeps playing.
            const auto v = *session.audioPart(part);
            require(v.warpPending && !v.preparing && !v.missing && v.reference == "Audio/Taiko.wav", "D73 the original plays until the copy is ready");
        }
        pumpUntil([&] { return !session.audioPart(part)->warpPending; }, "D73 the warped copy is rendered");
        require(session.audioPart(part)->file.existsAsFile() && !session.audioPart(part)->missing && session.audioPart(part)->reference != "Audio/Taiko.wav",
                "D73 the part plays its warped copy");
        // Feedback 6: Apply always starts again from the original positions.
        require(session.runAudioQuantise(eighths({ part }, false), moved).wasOk() && moved == 3 && session.warpMarkers(part) == markers,
                "D73 a second Apply quantizes the markers from their original positions again");
        require(session.undo() && session.warpMarkers(part) == markers && session.undo() && !session.isWarped(part)
                && near(session.partSecondsOf(part, found[0]), found[0], 1.0e-9), "D73 one undo step each");
        require(session.redo() && session.isWarped(part), "D73 redo");
        {
            // Feedback 6: markers are the transients. Raising the threshold makes the detected ones inactive: they
            // stop pulling, and come back with their warp.
            require(session.audioMarkers(part).size() == session.transients(part).size(), "D73 one marker per transient");
            session.setTransientThreshold(part, 0.0, true);
            require(session.audioMarkers(part).empty() && near(session.partSecondsOf(part, found[0]), found[0], 1.0e-6),
                    "D73 an inactive marker stops pulling");
            require(session.undo() && session.audioMarkers(part).size() == 3 && near(session.partSecondsOf(part, found[0]), 0.5, 1.0e-6),
                    "D73 back above the threshold, the marker pulls again");
            // A pentagon drag places one marker in time, one undo step; the others keep theirs.
            const auto warp = session.warpSecondsAt(part, 1.4);
            require(session.moveWarpMarker(part, found[2], warp, audioQuantise::MarkerKind::own).wasOk()
                    && near(session.partSecondsOf(part, found[2]), 1.4, 1.0e-6) && near(session.partSecondsOf(part, found[0]), 0.5, 1.0e-6),
                    "D73 a pentagon drag moves its marker only");
            require(session.undo() && near(session.partSecondsOf(part, found[2]), 1.5, 1.0e-6), "D73 the pentagon drag undoes");
            // A transient added after Apply is a marker that pulls nothing.
            const auto between = session.sourceSecondsOf(part, 1.2);
            require(session.addTransient(part, between).wasOk() && session.audioMarkers(part).size() == 4
                    && near(session.partSecondsOf(part, between), 1.2, 1.0e-6), "D73 a new marker appears where the audio is");
            require(session.undo(), "D73 the added marker undoes");
        }
        require(session.resetWarp({ part }).wasOk() && !session.isWarped(part) && session.audioPart(part)->reference == "Audio/Taiko.wav",
                "D73 Reset warp plays the original");
        require(session.undo() && session.isWarped(part), "D73 Reset warp undoes");

        // ---- Save and reopen; a missing copy is rendered again ----
        const auto song = directory.getChildFile("Quantised.composer");
        require(session.save(song).wasOk(), "D73 save");
        const auto warpedReference = session.audioPart(part)->reference;
        {
            // Remaining gap closed, 2026-11-17: a save deletes the warped copies the edit no longer names.
            const auto audio = song.getChildFile(projectPackage::audioFolder);
            const auto stale = audio.getChildFile("Taiko warp deadbeef.wav"), crashed = audio.getChildFile(".Taiko warp 0a1b.wav.rendering");
            const auto imported = audio.getChildFile("Time warp take.wav");
            for (const auto& f : { stale, crashed, imported }) require(f.replaceWithText("x"), "D73 plant a file in Audio/");
            require(session.save(song).wasOk(), "D73 save again");
            require(!stale.exists() && !crashed.exists(), "D73 a save deletes the unused warped copies");
            require(imported.existsAsFile() && audio.getChildFile("Taiko.wav").existsAsFile()
                    && projectPackage::resolve(song, warpedReference).existsAsFile(), "D73 a save keeps the original, the playing copy and other media");
            int copies = 0;
            for (const auto& entry : juce::RangedDirectoryIterator(audio, false, "* warp *.wav", juce::File::findFiles)) copies += entry.getFile() != imported;
            require(copies == 1, "D73 only the copy the part plays is left (a render in flight keeps its hidden file)");
            imported.deleteFile();
        }
        {
            require(projectPackage::resolve(song, warpedReference).deleteFile(), "D73 delete the warped copy");
            ProjectSession reopened(directory.getChildFile("QuantiseReopen"));
            require(reopened.open(song).wasOk(), "D73 reopen");
            const auto again = AudioEditingChecks::audioParts(reopened).front().identity;
            require(reopened.isWarped(again) && reopened.warpMarkers(again).size() == markers.size() && reopened.transients(again).size() == 3,
                    "D73 markers and transients reopen");
            pumpUntil([&] { return !reopened.audioPart(again)->warpPending && !reopened.audioPart(again)->preparing; }, "D73 the missing copy is rendered again");
            require(reopened.audioPart(again)->file.existsAsFile(), "D73 the copy is back");
            // Feedback 6: a warp saved before markers were the transients is adopted once — each of its markers
            // gets a hand transient, so the part plays as before whatever the threshold.
            auto warp = again.getChildWithName("COMPOSER_WARP");
            warp.removeProperty("markers", nullptr);
            for (auto child : warp) child.removeProperty("k", nullptr);
            reopened.setTransientThreshold(again, 0.0, false);
            require(!near(reopened.partSecondsOf(again, found[0]), 0.5, 1.0e-4), "D73 an earlier warp without its transients would stop pulling");
            reopened.adoptEarlierWarp(again);
            const auto adopted = reopened.transients(again);
            require(near(reopened.partSecondsOf(again, found[0]), 0.5, 1.0e-6) && adopted.size() == 3
                    && std::all_of(adopted.begin(), adopted.end(), [](const ProjectSession::Transient& t) { return t.hand; }),
                    "D73 an earlier warp is adopted: its markers become hand transients and pull again");
        }

        // ---- Preview: rewritten in place, cancelled or applied as one step ----
        require(session.resetWarp({ part }).wasOk(), "D73 back to the original for the preview");
        auto request = eighths({ part }, false);
        request.settings.strength = 0.5;
        require(session.previewAudioQuantise(request, moved).wasOk() && moved == 3 && session.audioQuantisePreviewing(), "D73 a preview at 50 %");
        require(near(session.partSecondsOf(part, found[0]), (found[0] + 0.5) / 2, 1.0e-6), "D73 50 % moves halfway");
        request.settings.strength = 1.0;
        require(session.previewAudioQuantise(request, moved).wasOk() && near(session.partSecondsOf(part, found[0]), 0.5, 1.0e-6), "D73 the preview recomputes");
        require(session.cancelAudioQuantisePreview() && !session.isWarped(part), "D73 Cancel restores the part");
        require(session.previewAudioQuantise(request, moved).wasOk(), "D73 preview again");
        session.applyAudioQuantisePreview();
        require(session.isWarped(part) && session.undo() && !session.isWarped(part), "D73 an applied preview is one undo step");

        // ---- Slice: pieces with their attacks on the grid ----
        request = eighths({ part }, true);
        require(session.runAudioQuantise(request, moved).wasOk() && moved == 3, "D73 Slice moves three attacks");
        auto pieces = AudioEditingChecks::audioParts(session);
        require(pieces.size() == 4, "D73 four pieces");
        const std::vector<double> targets { 0.5, 1.0, 1.5 };
        for (size_t i = 1; i < pieces.size(); ++i)
        {
            const auto v = *session.audioPart(pieces[i].identity);
            // The piece's start reaches back the crossfade before its cut, itself a crossfade before the attack.
            require(near(v.startSeconds, targets[i - 1] - 2 * request.crossfade, 1.0e-6), ("D73 piece " + juce::String((int) i) + " lands its attack on the grid").toRawUTF8());
            require(near(v.overlapInSeconds, request.crossfade, 1.0e-6) && near(v.fadeInSeconds, request.crossfade, 1.0e-6), "D73 each cut crossfades");
        }
        // 1.02 → 1.0 moves less earlier than 0.53 → 0.5: the second piece is stretched to close the gap.
        require(session.isWarped(pieces[1].identity) && near(session.audioPart(pieces[1].identity)->stretch, 1.0), "D73 a gap is closed by warping the earlier piece longer");
        require(session.undo() && AudioEditingChecks::audioParts(session).size() == 1, "D73 Slice is one undo step");

        // ---- A phase-coherent group: the guide's moves for every part ----
        require(session.addAudioTrack().wasOk(), "D73 a second track");
        const auto room = importBursts(session, writeBursts(sources.getChildFile("Room.wav"), 2.5, { 0.535, 1.025, 1.475 }));
        detect(session, room);
        request = eighths({ part, room }, false);
        // No guide: each part follows its own attacks.
        require(!session.isGuidePart(part) && !session.isGuidePart(room), "D73 no part is a guide until flagged");
        require(session.runAudioQuantise(request, moved).wasOk() && moved == 6, "D73 without a guide every part quantizes on its own");
        const auto roomAttack = session.transients(room)[1].seconds;
        require(near(session.partSecondsOf(room, roomAttack), 1.0, 1.0e-6) && near(session.partSecondsOf(part, found[1]), 1.0, 1.0e-6)
                && !near(roomAttack, found[1], 1.0e-3), "D73 each part's own attack lands on the grid");
        require(session.undo(), "D73 undo the independent quantize");
        // Both guides: their attacks 5 ms apart merge into one hit each.
        require(session.setGuideParts({ part, room }, true).wasOk() && session.isGuidePart(part) && session.isGuidePart(room), "D73 two guides");
        require(session.runAudioQuantise(request, moved).wasOk() && moved == 3, "D73 two guides' close attacks merge");
        require(session.undo() && session.setGuideParts({ room }, false).wasOk() && !session.isGuidePart(room), "D73 the room is no guide again");
        require(session.undo() && session.isGuidePart(room) && session.redo() && !session.isGuidePart(room), "D73 the guide flag is one undo step");
        require(session.runAudioQuantise(request, moved).wasOk() && moved == 3, "D73 the group warps from the guide");
        for (size_t i = 0; i < 3; ++i)
        {
            const auto guideMove = session.partSecondsOf(part, found[i]) - found[i];
            const auto roomMove = session.partSecondsOf(room, found[i]) - found[i];
            require(near(guideMove, roomMove, 1.0e-6), "D73 both parts move by the same amount at each guide attack");
        }
        require(session.undo(), "D73 undo the group");
        request.slice = true;
        require(session.runAudioQuantise(request, moved).wasOk(), "D73 the group slices from the guide");
        pieces = AudioEditingChecks::audioParts(session);
        require(pieces.size() == 8, "D73 both parts are cut at the same moments");
        std::vector<double> starts[2];
        for (const auto& p : pieces) starts[p.track == pieces.front().track ? 0 : 1].push_back(session.audioPart(p.identity)->startSeconds);
        std::sort(starts[0].begin(), starts[0].end());
        std::sort(starts[1].begin(), starts[1].end());
        require(starts[0].size() == 4 && starts[1].size() == 4, "D73 four pieces per part");
        for (size_t i = 0; i < 4; ++i) require(near(starts[0][i], starts[1][i], 1.0e-9), "D73 the pieces of both parts move together");

        // ---- The threshold picks the transients without a new detection ----
        require(session.addAudioTrack().wasOk(), "D73 a ghost-note track");
        const auto ghost = importBursts(session, writeBursts(sources.getChildFile("Ghost.wav"), 2.0, { 0.5, 1.0, 1.5 }, { 0.8f, 0.05f, 0.8f }));
        require(session.transients(ghost).empty(), "D73 a part starts with no markers (Find markers detects)");
        detect(session, ghost);
        {
            // A detection saved before the threshold (no peaks): every attack counts, whatever the threshold, until
            // Find markers detects it again.
            auto state = ghost; // the identity is the part's state
            const auto stored = state["composerTransients"].toString();
            juce::StringArray legacy;
            for (const auto& token : juce::StringArray::fromTokens(stored, " ", {})) legacy.add(token.upToFirstOccurrenceOf(":", false, false));
            state.setProperty("composerTransients", legacy.joinIntoString(" "), nullptr);
            session.setTransientThreshold(ghost, -20.0, false);
            require(session.transients(ghost).size() == 3, "D73 a detection without peaks counts every attack");
            detect(session, ghost);
            require(session.transients(ghost).size() == 2, "D73 found again, the threshold picks");
            session.setTransientThreshold(ghost, audioQuantise::defaultThresholdDb, false);
        }
        require(session.transients(ghost).size() == 3 && session.ignoredTransients(ghost).empty(), "D73 at -30 dB the -26 dB ghost note counts");
        session.setTransientThreshold(ghost, -20.0, false);
        require(session.transients(ghost).size() == 2 && session.ignoredTransients(ghost).size() == 1
                && near(session.ignoredTransients(ghost).front().seconds, 1.0, 1.5 / rate), "D73 at -20 dB the ghost note is ignored");
        session.setTransientThreshold(ghost, audioQuantise::defaultThresholdDb, false);
        session.setTransientThreshold(ghost, -20.0, true);
        require(session.undo() && session.transients(ghost).size() == 3 && session.redo() && session.transients(ghost).size() == 2,
                "D73 the threshold is one undo step");
        session.setTransientThreshold(ghost, 6.0, true);
        require(near(session.transientThreshold(ghost), 0.0) && session.transients(ghost).empty(), "D73 the threshold stops at 0 dB");
        require(session.undo(), "D73 the threshold back to -20 dB");
        {
            // Feedback 6: Slice at markers cuts at every marker and moves nothing.
            const auto before = AudioEditingChecks::audioParts(session).size();
            const auto start = session.audioPart(ghost)->startSeconds, end = start + session.audioPart(ghost)->lengthSeconds;
            int cuts = 0;
            require(session.sliceAtMarkers({ ghost }, 0.005, cuts).wasOk() && cuts == 2 && AudioEditingChecks::audioParts(session).size() == before + 2,
                    "D73 Slice at markers cuts at the two markers");
            double low = 1.0e9, high = -1.0e9;
            for (const auto& info : AudioEditingChecks::audioParts(session))
                if (info.track == AudioEditingChecks::audioParts(session).back().track)
                    if (const auto v = session.audioPart(info.identity))
                    {
                        low = std::min(low, v->startSeconds);
                        high = std::max(high, v->startSeconds + v->lengthSeconds);
                    }
            require(near(low, start) && near(high, end), "D73 the pieces stay where the part was");
            require(session.undo() && AudioEditingChecks::audioParts(session).size() == before, "D73 Slice at markers is one undo step");
        }

        // ---- Refusals ----
        require(session.audioQuantiseRefusal({}).isNotEmpty() && session.audioQuantiseRefusal({ session.trackIdentity(0) }).isNotEmpty(),
                "D73 nothing or a non-part is refused");
        std::cout << "PASS: D73 audio quantise (session)\n";
    }
};
}
