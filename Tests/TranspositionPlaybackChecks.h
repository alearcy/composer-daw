#pragma once
// D78: the global transposition, played. MIDI in the real track graph (the start of a note decides its offset, its
// note off follows it, out-of-range notes are not played, an excluded track plays as written, a lane edit reaches a
// running graph); the renderer's pitch curve (a tone shifted with its length unchanged, a change mid-file switching
// at its sample, Tape speed plus offset); and an audio part through the session. Included after
// StretchModePlaybackChecks.h, whose helpers it reuses.

void checkTranspositionPlayback()
{
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("D78Playback-" + juce::Uuid().toString());
    folder.createDirectory();

    // ---- MIDI through the track graph ----------------------------------------------------------------------
    {
        composer::ProjectSession session(folder.getChildFile("Midi"));
        auto& engine = *te::Engine::getEngines()[0];
        auto& edit = *engine.getActiveEdits().getEdits()[0];
        auto& track = *te::getAudioTracks(edit)[0];
        for (auto* channel : te::getAudioTracks(edit)) channel->getOutput().setOutputToDefaultDevice(false);
        check(session.addPart(0, 0, 16).wasOk(), "D78 a part");
        te::MidiClip* clip = nullptr;
        for (auto* item : track.getClips()) if (auto* midi = dynamic_cast<te::MidiClip*>(item)) clip = midi;
        check(clip != nullptr, "D78 the part exists");
        const auto beat = [](double value) { return te::BeatPosition::fromBeats(value); };
        auto& sequence = clip->getSequence();
        sequence.addNote(60, beat(1.0), te::BeatDuration::fromBeats(2), 100, 0, nullptr); // crosses the change at 2
        sequence.addNote(62, beat(3.0), te::BeatDuration::fromBeats(1), 100, 0, nullptr);
        sequence.addNote(64, beat(5.0), te::BeatDuration::fromBeats(1), 100, 0, nullptr);
        sequence.addNote(126, beat(3.0), te::BeatDuration::fromBeats(1), 100, 0, nullptr); // +3 is out of range
        edit.dispatchPendingUpdatesSynchronously();
        check(session.addTransposition(2.0, 3).wasOk() && session.addTransposition(4.5, -2).wasOk(), "D78 +3 at beat 2, -2 at 4.5");
        check(session.notesOutOfTranspositionRange(0, 16) == 1, "D78 one note is out of range");

        const double rate = 44100.0;
        const int block = 256;
        const auto samplesFor = [rate](double beats) { return static_cast<int64_t>(beats * 0.5 * rate); }; // 120 bpm
        struct Heard { int64_t sample; int pitch; bool on; };
        const auto run = [&](GraphRunner& runner, double untilBeat)
        {
            std::vector<Heard> heard;
            while (runner.position < samplesFor(untilBeat))
            {
                const auto start = runner.position;
                runner.step();
                for (const auto& m : runner.midi)
                    if (m.isNoteOn() || m.isNoteOff())
                        heard.push_back({ start + juce::roundToInt(m.getTimeStamp() * rate), m.getNoteNumber(), m.isNoteOn() });
            }
            return heard;
        };
        const auto find = [](const std::vector<Heard>& heard, int pitch, bool on)
        {
            for (const auto& h : heard) if (h.pitch == pitch && h.on == on) return h.sample;
            return int64_t(-1);
        };
        {
            GraphRunner runner(track, rate, block);
            const auto heard = run(runner, 7.0);
            if (std::getenv("D78_DUMP")) for (const auto& h : heard) std::cout << "  " << h.sample << " " << h.pitch << (h.on ? " on\n" : " off\n");
            // Tracktion ends a clip's note a few samples before its end (as without transposition).
            const auto near = [&](int64_t sample, double beats) { return sample >= 0 && std::abs(sample - samplesFor(beats)) <= 8; };
            check(near(find(heard, 60, true), 1.0) && near(find(heard, 60, false), 3.0),
                  "D78 a note started before the change plays and ends at its own pitch");
            check(near(find(heard, 65, true), 3.0) && near(find(heard, 65, false), 4.0), "D78 a note after +3 sounds three semitones up");
            check(near(find(heard, 62, true), 5.0) && near(find(heard, 62, false), 6.0), "D78 a note after -2 sounds two semitones down");
            check(find(heard, 64, true) < 0, "D78 nothing sounds at a written pitch where an offset is in force");
            check(std::none_of(heard.begin(), heard.end(), [](const Heard& h) { return h.pitch >= 126; }),
                  "D78 a note outside 0-127 is neither started nor stopped");
            std::cout << "D78 MIDI render: " << heard.size() << " messages, offsets by note start\n";
        }
        {
            // An event moved under a held note: its note off still reaches the pitch it started at.
            GraphRunner runner(track, rate, block);
            run(runner, 3.5); // 65 (62 + 3) is held
            const auto events = session.transpositions();
            auto moved = events;
            for (auto& e : moved) if (e.semitones == 3) e.semitones = 7;
            check(session.updateTranspositions(moved, "Edit transposition").wasOk(), "D78 change +3 to +7 while 65 is held");
            const auto heard = run(runner, 4.5);
            check(find(heard, 65, false) >= 0 && find(heard, 69, false) < 0, "D78 the held note is released at the pitch it started at");
            check(session.undo(), "D78 undo the change");
        }
        {
            check(session.setFollowsTransposition({ track.state }, {}, false).wasOk(), "D78 the track plays as written");
            GraphRunner runner(track, rate, block);
            const auto heard = run(runner, 7.0);
            check(find(heard, 62, true) >= 0 && find(heard, 64, true) >= 0 && find(heard, 65, true) < 0 && find(heard, 126, true) >= 0,
                  "D78 an excluded track plays every note as written");
            check(session.setFollowsTransposition({ track.state }, {}, true).wasOk(), "D78 the track follows again");
        }
        {
            // A lane edit reaches a running graph: the snapshot is republished, not the graph rebuilt.
            GraphRunner runner(track, rate, block);
            check(session.resetTransposition().wasOk(), "D78 reset");
            const auto heard = run(runner, 7.0);
            check(find(heard, 62, true) >= 0 && find(heard, 64, true) >= 0 && find(heard, 65, true) < 0,
                  "D78 after a reset the same graph plays as written");
        }
        {
            std::set<int> written;
            for (auto* note : clip->getSequence().getNotes()) written.insert(note->getNoteNumber());
            check(written == std::set<int>({ 60, 62, 64, 126 }), "D78 nothing written changes");
        }
    }

    // ---- The renderer's pitch curve --------------------------------------------------------------------------
    namespace aq = composer::audioQuantise;
    using composer::stretch::Mode;
    const double rate = 48000;
    std::atomic<bool> cancel { false };
    std::atomic<float> progress { 0 };
    const auto tone = writeToneWave(folder.getChildFile("tone.wav"), rate, 2.0, 440.0, 0.5f);
    const auto up3 = 440.0 * std::pow(2.0, 3.0 / 12.0);
    for (const auto mode : { Mode::polyphonic, Mode::rhythmic, Mode::light })
    {
        aq::Plan plan;
        plan.mode = mode;
        plan.pitch = { { 0.0, 3 } };
        const auto file = folder.getChildFile("up3 " + composer::stretch::idOf(mode) + ".wav");
        check(aq::renderStretch(tone, file, plan, cancel, progress), "D78 renders a transposed copy");
        double fileRate = 0;
        const auto audio = readWhole(file, fileRate);
        const auto hertz = frequencyOf(audio, rate, 0.3, 1.7);
        std::cout << "D78 " << composer::stretch::nameOf(mode) << " +3: " << juce::String(hertz, 1) << " Hz, "
                  << audio.getNumSamples() << " samples\n";
        check(audio.getNumSamples() == static_cast<int>(rate * 2.0) && std::abs(hertz - up3) < up3 * 0.01,
              ("D78 +3 sounds a minor third up at the same length: " + composer::stretch::nameOf(mode)).toRawUTF8());
    }
    {
        aq::Plan plan;
        plan.pitch = { { 0.0, 0 }, { 1.0, 3 } };
        const auto file = folder.getChildFile("change.wav");
        check(aq::renderStretch(tone, file, plan, cancel, progress), "D78 renders a change mid-file");
        double fileRate = 0;
        const auto audio = readWhole(file, fileRate);
        const auto before = frequencyOf(audio, rate, 0.3, 0.95), after = frequencyOf(audio, rate, 1.08, 1.7);
        std::cout << "D78 change at 1 s: " << juce::String(before, 1) << " Hz then " << juce::String(after, 1) << " Hz\n";
        check(std::abs(before - 440.0) < 4.4 && std::abs(after - up3) < up3 * 0.01, "D78 the pitch switches at the change");
    }
    {
        aq::Plan plan;
        plan.mode = Mode::tape;
        plan.ratio = 2.0;
        plan.pitch = { { 0.0, 3 } };
        const auto file = folder.getChildFile("tape.wav");
        check(aq::renderStretch(tone, file, plan, cancel, progress), "D78 renders Tape with an offset");
        double fileRate = 0;
        const auto audio = readWhole(file, fileRate);
        const auto wanted = 220.0 * std::pow(2.0, 3.0 / 12.0);
        const auto hertz = frequencyOf(audio, rate, 0.6, 3.4);
        std::cout << "D78 Tape 200 % +3: " << juce::String(hertz, 1) << " Hz\n";
        check(audio.getNumSamples() == static_cast<int>(rate * 4.0) && std::abs(hertz - wanted) < wanted * 0.01,
              "D78 Tape keeps its speed as pitch and adds the offset");
    }
    check(aq::stretchKey("Audio/a.wav", {}) != aq::stretchKey("Audio/a.wav", { {}, 1.0, Mode::polyphonic, {}, { { 0.0, 3 } } }),
          "D78 a transposed copy has its own name");

    // ---- An audio part through the session -----------------------------------------------------------------
    {
        composer::ProjectSession session(folder.getChildFile("Audio"));
        auto& edit = *te::Engine::getEngines()[0]->getActiveEdits().getEdits()[0];
        check(session.addAudioTrack().wasOk(), "D78 an audio track");
        check(session.importAudio({ tone }, session.selectedTrackIdentity(), 0).wasOk(), "D78 import the tone");
        finishImport(session);
        const auto part = onlyAudioPart(session);
        check(session.addTransposition(0.0, 3).wasOk(), "D78 +3 from bar 1");
        waitForStretch(session, part);
        auto audio = renderBuffer(edit, rate, 512, 2.5);
        auto hertz = frequencyOf(audio, rate, 0.3, 1.7);
        std::cout << "D78 session audio part +3: " << juce::String(hertz, 1) << " Hz\n";
        check(std::abs(hertz - up3) < up3 * 0.01 && std::abs(soundingUntil(audio, rate, 0.05f) - 2.0) < 0.03,
              "D78 an audio part follows the offset with its length unchanged");
        check(session.setFollowsTransposition({ session.selectedTrackIdentity() }, {}, false).wasOk(), "D78 exclude the audio track");
        waitForStretch(session, part);
        audio = renderBuffer(edit, rate, 512, 2.5);
        hertz = frequencyOf(audio, rate, 0.3, 1.7);
        check(std::abs(hertz - 440.0) < 4.4, "D78 an excluded audio track plays as written");
    }

    folder.deleteRecursively();
    std::cout << "PASS: D78 transposition played\n";
}
