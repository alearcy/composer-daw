#pragma once
// D82: bounce in place. A MIDI track (an instrument with a release on two MIDI parts, an audio part between them)
// with two inserts, the fader and a send is bounced at each signal point to a new track: with the source parts muted
// the project must play what it played (which also proves that nothing is printed twice or left out, that sends and
// the fader are taken over, and that overlapping tails sum). Replace part puts audio in place of the parts with the
// inserts and fader still acting. Included after FreezePlaybackChecks.h, whose effect and helpers it reuses.

namespace
{
// A sine at the held note's pitch from phase zero, with a quarter-second linear release after the note ends.
struct BounceReleaseInstrument : composer::HeldNoteInstrument
{
    void prepareToPlay(double rate, int) override { sampleRate = rate; }
    void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& midi) override
    {
        audio.clear();
        int from = 0;
        const auto play = [&](int to)
        {
            const auto fall = 1.0 / (0.25 * sampleRate);
            for (int i = from; i < to; ++i)
            {
                if (!held) level = std::max(0.0, level - fall);
                if (level <= 0.0) continue;
                for (int c = 0; c < audio.getNumChannels(); ++c) audio.setSample(c, i, 0.25f * static_cast<float>(level * std::sin(phase)));
                phase += step;
            }
        };
        for (const auto event : midi)
        {
            play(event.samplePosition);
            from = event.samplePosition;
            const auto message = event.getMessage();
            if (message.isNoteOn())
            {
                note = message.getNoteNumber(); held = true; level = 1.0; phase = 0;
                step = juce::MathConstants<double>::twoPi * juce::MidiMessage::getMidiNoteInHertz(note) / sampleRate;
            }
            else if (message.isNoteOff() && message.getNoteNumber() == note) held = false;
        }
        play(audio.getNumSamples());
    }
    double sampleRate = 48000, phase = 0, step = 0, level = 0;
    int note = -1;
    bool held = false;
};

int bounceTracks() { return composer::channelTracks(freezeEdit()).size(); }
double bouncePartSeconds(const juce::ValueTree& part)
{
    auto* clip = te::findClipForState(freezeEdit(), part);
    return clip != nullptr ? clip->getPosition().getLength().inSeconds() : -1.0;
}
// The part of a track that starts at the given second.
juce::ValueTree bouncePartAt(composer::ProjectSession& session, int track, double seconds)
{
    for (const auto& part : partsOn(session, track))
        if (auto* clip = te::findClipForState(freezeEdit(), part); clip != nullptr && std::abs(clip->getPosition().getStart().inSeconds() - seconds) < 0.01) return part;
    return {};
}
}

void checkBouncePlayback()
{
    using Session = composer::ProjectSession;
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("D82Bounce-" + juce::Uuid().toString());
    folder.createDirectory();
    Session session(folder.getChildFile("Settings"));
    auto& engine = *te::Engine::getEngines()[0];
    const auto device = engine.getDeviceManager().getSampleRate();
    const double rate = device > 0 ? device : 48000.0;
    engine.getPluginManager().createPluginInstance = [](const juce::PluginDescription& d, double, int, juce::String&)
        -> std::unique_ptr<juce::AudioPluginInstance>
    {
        if (d.isInstrument) return std::make_unique<BounceReleaseInstrument>();
        return std::make_unique<FreezeScaleEffect>(d.uniqueId);
    };
    juce::PluginDescription synth, half, most;
    BounceReleaseInstrument().fillInPluginDescription(synth);
    FreezeScaleEffect(0xD811).fillInPluginDescription(half);
    FreezeScaleEffect(0xD812).fillInPluginDescription(most);

    // A4 over the first second, a tone over the second, E5 from 2.5 s to 3 s: each note rings a quarter second on.
    const auto track = session.trackIdentity(0);
    for (const auto& p : partsOn(session, 0)) check(session.deleteParts({ p }).wasOk(), "D82 a clean track");
    check(session.selectTrack(0) && session.loadInstrument(synth).wasOk(), "D82 an instrument with a release");
    const auto beats = [](double seconds) { return freezeEdit().tempoSequence.toBeats(te::TimePosition::fromSeconds(seconds)).inBeats(); };
    check(session.addParts({ { 0, 0, beats(1.0) }, { 0, beats(2.5), beats(0.5) } }).wasOk(), "D82 two MIDI parts");
    std::vector<juce::ValueTree> added;
    check(session.selectPart(partsOn(session, 0)[0]) && session.addNotes({ { 0, beats(1.0), 69, 100 } }, added).wasOk(), "D82 A4 for a second");
    check(session.selectPart(partsOn(session, 0)[1]) && session.addNotes({ { 0, beats(0.5), 76, 100 } }, added).wasOk(), "D82 E5 for half a second");
    const auto tone = writeToneWave(folder.getChildFile("tone220.wav"), rate, 2.0, 220, 0.3f);
    check(te::getAudioTracks(freezeEdit())[0]->insertWaveClip("Tone", tone, { { te::TimePosition::fromSeconds(1.0), te::TimeDuration::fromSeconds(1.0) }, {} }, false) != nullptr,
          "D82 an audio part between them");
    for (const auto& p : partsOn(session, 0)) if (session.isAudioPart(p)) waitForStretch(session, p);
    check(session.loadEffect(half, track).wasOk() && session.loadEffect(most, track).wasOk() && session.setTrackGainDb(track, -6.0).wasOk(),
          "D82 two inserts and the fader");
    check(session.sendToNewChannel({ track }, composer::trackRole::Role::fx).wasOk() && session.fxBuses().size() == 1, "D82 a send to an FX track");
    check(partsOn(session, 0).size() == 3, "D82 three parts");

    const double seconds = 3.6;
    const auto upTo = static_cast<int>(rate * seconds);
    const int declick = 64; // Tracktion fades a file's first 40 samples in where playback starts
    auto reference = renderBuffer(freezeEdit(), rate, 512, seconds);
    check(reference.getMagnitude(0, upTo) > 0.01f, "D82 the live track sounds");
    const auto residual = [&](int from, int to) { return residualDb(reference, renderBuffer(freezeEdit(), rate, 512, seconds), from, to); };
    const auto same = [&](const juce::String& what)
    {
        const auto db = residual(declick, upTo);
        check(db < -90.0, ("D82 " + what + ": residual " + juce::String(db, 1) + " dB").toRawUTF8());
    };
    const auto audioFiles = [&] { return session.mediaRoot().getChildFile("Audio").findChildFiles(juce::File::findFiles, false, "*Bounce*.wav").size(); };
    const Session::BounceSource whole { {}, { track } };
    const int tracksBefore = bounceTracks();

    // The plan: the selected tracks whole when no part is selected, the selected parts otherwise; muted parts are out.
    Session::BounceSettings settings;
    settings.tailSeconds = 0.5;
    {
        auto plan = session.bouncePlan(settings, whole);
        check(plan.targets.size() == 3 && plan.tracks == 1 && plan.skipped.isEmpty() && plan.refusal.isEmpty(), "D82 a track with no part selected bounces whole");
        plan = session.bouncePlan(settings, { { bouncePartAt(session, 0, 2.5) }, { track } });
        check(plan.targets.size() == 1 && plan.targets[0].part == bouncePartAt(session, 0, 2.5), "D82 given parts are the targets");
        check(session.setPartsMuted({ bouncePartAt(session, 0, 1.0) }, true).wasOk(), "D82 mute the tone");
        check(session.bouncePlan(settings, whole).targets.size() == 2, "D82 muted parts are skipped");
        check(session.undo(), "D82 unmute");
    }

    // New track, at each signal point.
    const std::pair<Session::BounceSignal, const char*> points[] = { { Session::BounceSignal::instrument, "Instrument" },
                                                                    { Session::BounceSignal::postInsert, "Post-insert" },
                                                                    { Session::BounceSignal::postFader, "Post-fader" } };
    for (const auto& [signal, label] : points)
    {
        const juce::String at(label);
        if (signal == Session::BounceSignal::postFader)
        {
            // Sends are not copied post-fader: the comparison is made without the send.
            check(session.removeSend(track, session.fxBuses().front().bus).wasOk(), "D82 the send removed");
            reference = renderBuffer(freezeEdit(), rate, 512, seconds);
        }
        settings.newTrack = true;
        settings.signal = signal;
        const auto history = session.undoDescription();
        const auto filesBefore = audioFiles();
        int parts = 0, tracks = 0;
        const auto result = session.bounceInPlace(settings, whole, {}, &parts, &tracks);
        check(result.wasOk() && parts == 3 && tracks == 1, ("D82 bounce to a new track, " + at + ": " + result.getErrorMessage()).toRawUTF8());
        check(session.undoDescription() == "Bounce in Place", ("D82 one undo step: " + session.undoDescription()).toRawUTF8());
        check(bounceTracks() == tracksBefore + 1 && session.trackName(session.trackIdentity(1)) == session.trackName(track) + " Bounce",
              ("D82 the new track is directly below: " + session.trackName(session.trackIdentity(1))).toRawUTF8());
        check(composer::trackKind::isAudio(session.trackIdentity(1)), "D82 it is an audio track");
        const auto sources = partsOn(session, 0);
        const auto bounced = partsOn(session, 1);
        check(sources.size() == 3 && session.partMuted(sources[0]) && session.partMuted(sources[1]) && session.partMuted(sources[2]), "D82 the source parts are muted");
        check(bounced.size() == 3 && session.isAudioPart(bounced[0]) && session.isAudioPart(bounced[1]) && session.isAudioPart(bounced[2]), "D82 one audio part per part");
        check(audioFiles() == filesBefore + 3, "D82 one file per part");
        // The first part keeps the quarter second that rings; the tone has no tail to keep.
        check(std::abs(bouncePartSeconds(bouncePartAt(session, 1, 0.0)) - 1.25) < 0.01 && std::abs(bouncePartSeconds(bouncePartAt(session, 1, 1.0)) - 1.0) < 0.01 && std::abs(bouncePartSeconds(bouncePartAt(session, 1, 2.5)) - 0.75) < 0.01,
              ("D82 a part is as long as its source and its audible tail: " + juce::String(bouncePartSeconds(bounced[0]), 3) + " " + juce::String(bouncePartSeconds(bounced[1]), 3)
               + " " + juce::String(bouncePartSeconds(bounced[2]), 3)).toRawUTF8());
        for (const auto& p : bounced) waitForStretch(session, p);
        same("the new track plays as the source did, " + at);
        const auto effects = session.effectNames(session.trackIdentity(1)).size();
        check(effects == (signal == Session::BounceSignal::instrument ? 2 : 0), ("D82 the inserts that are not printed are copied, " + at + ": " + juce::String(effects)).toRawUTF8());
        check(std::abs(session.trackGainDb(session.trackIdentity(1)) - (signal == Session::BounceSignal::postFader ? 0.0 : -6.0)) < 0.01, ("D82 the fader, " + at).toRawUTF8());
        check(session.lastBounceSettings() == settings, "D82 the last choices are remembered");
        {
            const bool undone = session.undo();
            check(undone && bounceTracks() == tracksBefore && !session.partMuted(partsOn(session, 0)[0]) && session.undoDescription() == history,
                  ("D82 undo takes the track away and unmutes: " + juce::String(static_cast<int>(undone)) + " tracks " + juce::String(bounceTracks()) + " undo '" + session.undoDescription()
                   + "' was '" + history + "'").toRawUTF8());
        }
        same("live again after undo, " + at);
        check(session.redo() && bounceTracks() == tracksBefore + 1, "D82 redo");
        for (const auto& p : partsOn(session, 1)) waitForStretch(session, p);
        same("bounced again by redo, " + at);
        check(session.undo() && bounceTracks() == tracksBefore, "D82 and undo again");
    }

    // The file of a part holds that part only, with the whole tail.
    {
        settings.signal = Session::BounceSignal::postInsert;
        int parts = 0;
        check(session.bounceInPlace(settings, { { bouncePartAt(session, 0, 2.5) }, {} }, {}, &parts).wasOk() && parts == 1 && partsOn(session, 1).size() == 1, "D82 one selected part bounces alone");
        auto* wave = dynamic_cast<te::WaveAudioClip*>(te::findClipForState(freezeEdit(), partsOn(session, 1).front()));
        check(wave != nullptr, "D82 its part");
        double fileRate = 0;
        const auto audio = readAudio(wave->getOriginalFile(), &fileRate);
        check(audio.getNumChannels() == 2 && std::abs(audio.getNumSamples() / fileRate - 1.0) < 0.01,
              ("D82 the file is the part plus the tail, stereo: " + juce::String(audio.getNumSamples() / fileRate, 3) + " s").toRawUTF8());
        check(wave->getOriginalFile().getFileName().contains("Bounce"), "D82 the file is named after the part");
        check(!session.partMuted(bouncePartAt(session, 0, 0.0)) && !session.partMuted(bouncePartAt(session, 0, 1.0)) && session.partMuted(bouncePartAt(session, 0, 2.5)), "D82 only the bounced part is muted");
        same("one part bounced");
        check(session.undo(), "D82 undo");
    }

    // Replace part: the instrument only, whatever signal is asked for; the inserts and the fader still act.
    {
        settings.newTrack = false;
        settings.signal = Session::BounceSignal::postFader;
        check(settings.effectiveSignal() == Session::BounceSignal::instrument, "D82 replace prints the instrument only");
        int parts = 0, tracks = 0;
        const auto result = session.bounceInPlace(settings, whole, {}, &parts, &tracks);
        check(result.wasOk() && parts == 3 && tracks == 1 && bounceTracks() == tracksBefore, ("D82 replace the parts: " + result.getErrorMessage()).toRawUTF8());
        const auto now = partsOn(session, 0);
        check(now.size() == 3 && session.isAudioPart(now[0]) && session.isAudioPart(now[1]) && session.isAudioPart(now[2]), "D82 audio in place of every part");
        // The first part's tail stops at the tone; the last part keeps what rings.
        check(std::abs(bouncePartSeconds(bouncePartAt(session, 0, 0.0)) - 1.0) < 0.001 && std::abs(bouncePartSeconds(bouncePartAt(session, 0, 2.5)) - 0.75) < 0.01,
              ("D82 a tail stops at the next part: " + juce::String(bouncePartSeconds(bouncePartAt(session, 0, 0.0)), 3) + " " + juce::String(bouncePartSeconds(bouncePartAt(session, 0, 2.5)), 3)).toRawUTF8());
        check(session.effectNames(track).size() == 2, "D82 the inserts stay");
        for (const auto& p : now) waitForStretch(session, p);
        const auto first = residual(declick, static_cast<int>(rate * 1.0)), rest = residual(static_cast<int>(rate * 1.3), upTo);
        check(first < -90.0 && rest < -90.0, ("D82 replaced parts play as before through the inserts and fader: " + juce::String(first, 1) + " dB, " + juce::String(rest, 1) + " dB").toRawUTF8());
        check(session.undo() && !session.isAudioPart(bouncePartAt(session, 0, 0.0)), "D82 undo brings the MIDI back");
        same("live after the replace is undone");
    }

    // Cancel: no file, no history, nothing changed.
    {
        settings.newTrack = true;
        settings.signal = Session::BounceSignal::postInsert;
        const auto history = session.undoDescription();
        const auto files = audioFiles();
        int calls = 0;
        const auto cancelled = session.bounceInPlace(settings, whole, [&](const Session::BounceProgress& p) { ++calls; return p.part == 0; });
        check(cancelled.failed() && calls > 0 && audioFiles() == files && bounceTracks() == tracksBefore && session.undoDescription() == history,
              ("D82 a cancelled bounce leaves no file and no history: " + cancelled.getErrorMessage()).toRawUTF8());
        same("after a cancelled bounce");
    }

    // Refusals: a frozen track; a MIDI part with no instrument; a track that holds no parts.
    {
        check(session.freezeTracks({ track }).wasOk(), "D82 freeze the track");
        const auto history = session.undoDescription();
        const auto plan = session.bouncePlan(settings, whole);
        check(plan.targets.empty() && plan.skipped.size() == 1 && plan.skipped[0].contains("(frozen)") && plan.refusal == Session::frozenMessage, "D82 a frozen track is refused");
        check(session.bounceInPlace(settings, whole).getErrorMessage() == Session::frozenMessage && session.undoDescription() == history, "D82 the refusal leaves no history");
        check(session.undo() && !session.trackFrozen(track), "D82 thaw");

        check(session.addTrack().wasOk(), "D82 a second MIDI track");
        const auto bare = session.selectedTrackIdentity();
        int bareIndex = -1;
        for (int i = 0; i < bounceTracks(); ++i) if (session.trackIdentity(i) == bare) bareIndex = i;
        check(bareIndex > 0 && session.addParts({ { bareIndex, 0, 4 } }).wasOk(), "D82 a MIDI part with no instrument");
        auto refused = session.bouncePlan(settings, { {}, { bare } });
        check(refused.targets.empty() && refused.skipped.size() == 1 && refused.skipped[0].contains("(no instrument)") && refused.refusal.contains("no instrument"),
              ("D82 no instrument is refused: " + refused.refusal).toRawUTF8());
        refused = session.bouncePlan(settings, { {}, { track, bare } });
        check(session.bouncePlan(settings, { {}, { session.fxBuses().empty() ? juce::ValueTree() : session.fxBuses().front().track } }).targets.empty(), "D82 a routing channel is no target");
        check(refused.targets.size() == 3 && refused.tracks == 1 && refused.skipped.size() == 1, "D82 the rest is bounced when some targets are refused");
        int parts = 0;
        check(session.bounceInPlace(settings, { {}, { track, bare } }, {}, &parts).wasOk() && parts == 3, "D82 bounce the track that can");
        same("with a refused track beside it");
        check(session.undo(), "D82 undo");
    }

    // D78: under a transposition the files hold the written pitch and the bounced parts follow the lane, so the
    // offset is heard once.
    {
        const auto up3 = [](double hz) { return hz * std::pow(2.0, 3.0 / 12.0); };
        const auto near = [](double got, double wanted) { return std::abs(got - wanted) < wanted * 0.01; };
        // Tracktion tidies default track names on a posted message, writing into the undo history. The app delivers it
        // at once; this test must too, or a slow machine files it as a step of its own between the two undone below.
        const auto settle = [] { juce::MessageManager::getInstance()->runDispatchLoopUntil(500); };
        settle();
        check(session.addTransposition(0.0, 3).wasOk(), "D82 D78 +3 from bar 1");
        settle();
        for (const auto& p : partsOn(session, 0)) if (session.isAudioPart(p)) waitForStretch(session, p);
        auto audio = renderBuffer(freezeEdit(), rate, 512, seconds);
        check(near(frequencyOf(audio, rate, 0.1, 0.9), up3(440)) && near(frequencyOf(audio, rate, 1.1, 1.9), up3(220)), "D82 D78 MIDI and audio sound +3 before the bounce");
        check(session.bounceInPlace(settings, whole).wasOk(), "D82 D78 bounce under the transposition");
        settle();
        for (const auto& p : partsOn(session, 1)) waitForStretch(session, p);
        audio = renderBuffer(freezeEdit(), rate, 512, seconds);
        const auto midiHz = frequencyOf(audio, rate, 0.1, 0.9), audioHz = frequencyOf(audio, rate, 1.1, 1.9);
        check(near(midiHz, up3(440)) && near(audioHz, up3(220)),
              ("D82 D78 the bounce sounds +3 once: " + juce::String(midiHz, 1) + " Hz and " + juce::String(audioHz, 1) + " Hz").toRawUTF8());
        check(session.undo() && session.undo(), "D82 D78 undo the bounce and the transposition");
        for (const auto& p : partsOn(session, 0)) if (session.isAudioPart(p)) waitForStretch(session, p);
        same("after the transposition is undone");
    }

    // Save and reopen: the bounce, the muted sources and the last choices are in the document.
    {
        check(session.bounceInPlace(settings, whole).wasOk(), "D82 bounce before saving");
        const auto document = folder.getChildFile("Bounce.composer");
        check(session.save(document).wasOk() && session.open(document).wasOk(), "D82 save and reopen");
        check(session.lastBounceSettings() == settings && !session.isModified(), "D82 the last choices reopen with the document");
        check(partsOn(session, 1).size() == 3 && session.partMuted(partsOn(session, 0)[0]), "D82 the bounce reopens");
        for (const auto& p : partsOn(session, 1)) waitForStretch(session, p);
        same("reopened");
    }
    engine.getPluginManager().createPluginInstance = {};
    folder.deleteRecursively();
    std::cout << "D82 bounce PASS\n";
}
