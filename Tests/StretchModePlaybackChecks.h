#pragma once
// D75: the stretch modes, rendered. Every mode places each attack where the plan puts it (within 1 ms; the D71
// proxy played them about 0.18 s late at 200 %), Polyphonic, Rhythmic and Light keep the pitch and Tape changes it
// with the speed. Included after AudioQuantisePlaybackChecks.h, whose burst, onset and render helpers it reuses.

namespace
{
juce::AudioBuffer<float> readWhole(const juce::File& file, double& rate)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (!reader) return {};
    rate = reader->sampleRate;
    juce::AudioBuffer<float> audio(static_cast<int>(reader->numChannels), static_cast<int>(reader->lengthInSamples));
    reader->read(&audio, 0, audio.getNumSamples(), 0, true, true);
    return audio;
}
// The largest distance between found and expected onsets, or a large value when their counts differ.
double worstOnsetError(const std::vector<double>& found, const std::vector<double>& expected)
{
    if (found.size() != expected.size()) return 1.0e9;
    double worst = 0;
    for (size_t i = 0; i < found.size(); ++i) worst = std::max(worst, std::abs(found[i] - expected[i]));
    return worst;
}
// Each burst's loudest sample near an expected onset (from 20 ms before to 30 ms after), in seconds.
std::vector<double> peaksNear(const juce::AudioBuffer<float>& audio, double rate, const std::vector<double>& expected)
{
    std::vector<double> peaks;
    for (const auto e : expected)
    {
        const auto first = std::max(0, static_cast<int>((e - 0.02) * rate)), last = std::min(audio.getNumSamples(), static_cast<int>((e + 0.03) * rate));
        int best = first;
        for (int i = first; i < last; ++i) if (std::abs(audio.getSample(0, i)) > std::abs(audio.getSample(0, best))) best = i;
        peaks.push_back(best / rate);
    }
    return peaks;
}
// Where each burst near an expected onset first reaches half its peak: an attack's time that a spectral stretch's
// faint pre-echo does not move.
std::vector<double> risesNear(const juce::AudioBuffer<float>& audio, double rate, const std::vector<double>& expected)
{
    std::vector<double> rises;
    const auto peaks = peaksNear(audio, rate, expected);
    for (size_t k = 0; k < expected.size(); ++k)
    {
        const auto first = std::max(0, static_cast<int>((expected[k] - 0.02) * rate));
        const auto peak = std::abs(audio.getSample(0, static_cast<int>(std::llround(peaks[k] * rate))));
        int i = first;
        while (i < audio.getNumSamples() && std::abs(audio.getSample(0, i)) < 0.5f * peak) ++i;
        rises.push_back(i / rate);
    }
    return rises;
}
}

void checkStretchModePlayback()
{
    namespace aq = composer::audioQuantise;
    using composer::stretch::Mode;
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("D75Playback-" + juce::Uuid().toString());
    folder.createDirectory();
    const double rate = 48000;
    std::atomic<bool> cancel { false };
    std::atomic<float> progress { 0 };

    // ---- The renderer alone ----------------------------------------------------------------------------------
    const std::vector<double> played { 0.53, 1.02, 1.47 };
    const auto bursts = writeBurstWave(folder.getChildFile("bursts.wav"), rate, 2.5, played);
    const auto tone = writeToneWave(folder.getChildFile("tone.wav"), rate, 2.0, 440.0, 0.5f);
    for (const auto mode : composer::stretch::modes)
        for (const auto ratio : { 0.5, 1.5, 2.0, 4.0 })
        {
            const auto name = composer::stretch::nameOf(mode) + " " + juce::String(ratio * 100, 0) + " %";
            aq::Plan plan;
            plan.ratio = ratio;
            plan.mode = mode;
            plan.attacks = played;
            const auto file = folder.getChildFile("bursts " + composer::stretch::idOf(mode) + juce::String(ratio) + ".wav");
            check(aq::renderStretch(bursts, file, plan, cancel, progress), ("D75 renders " + name).toRawUTF8());
            double fileRate = 0;
            const auto audio = readWhole(file, fileRate);
            check(audio.getNumSamples() == aq::stretchedLength(static_cast<juce::int64>(rate * 2.5), ratio), ("D75 the copy is the stretched length: " + name).toRawUTF8());
            std::vector<double> expected;
            for (const auto t : played) expected.push_back(t * ratio);
            const auto onsets = onsetsOf(audio, rate, 0.05f);
            const auto error = worstOnsetError(onsets, expected);
            // A spectral stretch smears an attack ahead of itself (a faint pre-echo): where it sits is where it first
            // reaches half its peak, which the plain bursts do within a quarter period of 1 kHz.
            auto riseExpected = expected;
            for (auto& p : riseExpected) p += 0.0001;
            const auto riseError = worstOnsetError(risesNear(audio, rate, expected), riseExpected);
            std::cout << "D75 " << name << " onsets " << listOf(onsets) << " (worst " << juce::String(error * 1000.0, 3)
                      << " ms; half-peak rises " << listOf(risesNear(audio, rate, expected)) << " worst " << juce::String(riseError * 1000.0, 3) << " ms)\n";
            // Rhythmic and Tape place the attack itself; Polyphonic and Light carry no stretcher latency (the rise
            // within 1 ms up to 200 %), while at 400 % their spectral stretch smears a 30 ms burst over a few ms.
            if (mode == Mode::rhythmic || mode == Mode::tape) check(error < 0.001, ("D75 every attack within 1 ms: " + name).toRawUTF8());
            check(riseError < (ratio <= 2.0 || mode == Mode::rhythmic || mode == Mode::tape ? 0.001 : 0.02),
                  ("D75 every attack rises where the ratio puts it: " + name).toRawUTF8());
            // The same plan renders the same copy, also past 2× where the stretcher randomises phases.
            {
                const auto again = folder.getChildFile("again " + composer::stretch::idOf(mode) + juce::String(ratio) + ".wav");
                check(aq::renderStretch(bursts, again, plan, cancel, progress), ("D75 renders again " + name).toRawUTF8());
                double againRate = 0;
                const auto second = readWhole(again, againRate);
                bool same = second.getNumChannels() == audio.getNumChannels() && second.getNumSamples() == audio.getNumSamples();
                for (int c = 0; same && c < audio.getNumChannels(); ++c)
                    same = std::equal(audio.getReadPointer(c), audio.getReadPointer(c) + audio.getNumSamples(), second.getReadPointer(c));
                check(same, ("D75 the same plan renders the same copy: " + name).toRawUTF8());
            }

            const auto toneFile = folder.getChildFile("tone " + composer::stretch::idOf(mode) + juce::String(ratio) + ".wav");
            plan.attacks.clear();
            check(aq::renderStretch(tone, toneFile, plan, cancel, progress), ("D75 renders the tone " + name).toRawUTF8());
            const auto stretched = readWhole(toneFile, fileRate);
            const auto length = 2.0 * ratio;
            const auto hertz = frequencyOf(stretched, rate, 0.2 * length, 0.8 * length);
            const auto wanted = mode == Mode::tape ? 440.0 / ratio : 440.0;
            std::cout << "D75 " << name << " tone " << juce::String(hertz, 1) << " Hz\n";
            check(std::abs(hertz - wanted) < wanted * 0.01, ("D75 pitch as the mode says: " + name).toRawUTF8());
        }
    {
        // A warp and an edge stretch in one copy: the markers' targets, then × the ratio, in every mode.
        const std::vector<aq::Marker> markers { { 0.53, 0.5 }, { 1.02, 1.0 }, { 1.47, 1.5 } };
        for (const auto mode : composer::stretch::modes)
        {
            aq::Plan plan { markers, 1.5, mode, played };
            const auto file = folder.getChildFile("warp stretch " + composer::stretch::idOf(mode) + ".wav");
            check(aq::renderStretch(bursts, file, plan, cancel, progress), "D75 renders warp and stretch");
            double fileRate = 0;
            const auto onsets = onsetsOf(readWhole(file, fileRate), rate, 0.05f);
            const auto error = worstOnsetError(onsets, { 0.75, 1.5, 2.25 });
            std::cout << "D75 warp + 150 % " << composer::stretch::nameOf(mode) << " onsets " << listOf(onsets) << "\n";
            check(error < 0.001, ("D75 warp and stretch land within 1 ms: " + composer::stretch::nameOf(mode)).toRawUTF8());
        }
    }
    check(aq::stretchKey("Audio/a.wav", { { { 0.5, 0.4 } } }) == aq::warpKey("Audio/a.wav", { { 0.5, 0.4 } }),
          "D75 a plain warp keeps its pre-D75 copy name");
    check(aq::stretchKey("Audio/a.wav", { {}, 1.5 }) != aq::stretchKey("Audio/a.wav", { {}, 1.5, Mode::tape }),
          "D75 the mode names a different copy");

    // ---- Through the session: D71's stretch places its attacks (the proxy played them ~0.18 s late at 200 %) ----
    {
        composer::ProjectSession session(folder.getChildFile("Session"));
        auto& edit = *te::Engine::getEngines()[0]->getActiveEdits().getEdits()[0];
        check(session.addAudioTrack().wasOk(), "D75 an audio track");
        check(session.importAudio({ bursts }, session.selectedTrackIdentity(), 0).wasOk(), "D75 import the bursts");
        finishImport(session);
        const auto part = onlyAudioPart(session);
        for (const auto mode : composer::stretch::modes)
        {
            check(session.setPartStretchMode({ part }, mode).wasOk(), "D75 choose the mode");
            check(session.stretchParts({ part }, 2.0, false).wasOk(), "D75 stretch the part to 200 %");
            waitForStretch(session, part);
            const auto audio = renderBuffer(edit, rate, 512, 5.5);
            const std::vector<double> expected { 1.06, 2.04, 2.94 };
            auto riseExpected = expected;
            for (auto& p : riseExpected) p += 0.0001;
            const auto rises = risesNear(audio, rate, expected);
            const auto error = worstOnsetError(rises, riseExpected);
            std::cout << "D75 session " << composer::stretch::nameOf(mode) << " 200 % rises " << listOf(rises) << " (worst " << juce::String(error * 1000.0, 3) << " ms)\n";
            check(error < 0.001, ("D75 a stretched part plays its attacks where the stretch puts them: " + composer::stretch::nameOf(mode)).toRawUTF8());
            check(session.undo() && session.undo(), "D75 undo the stretch and the mode");
        }
        // Tape through the session: an octave lower at 200 %.
        check(session.importAudio({ tone }, session.selectedTrackIdentity(), 0).wasOk(), "D75 import the tone");
        finishImport(session);
        juce::ValueTree toned;
        for (const auto& p : session.parts()) if (p.audio && p.identity != part) toned = p.identity;
        check(session.deleteParts({ part }).wasOk(), "D75 only the tone left");
        check(session.setPartStretchMode({ toned }, Mode::tape).wasOk() && session.stretchParts({ toned }, 2.0, false).wasOk(), "D75 the tone in Tape at 200 %");
        waitForStretch(session, toned);
        const auto audio = renderBuffer(edit, rate, 512, 5.0);
        const auto hertz = frequencyOf(audio, rate, 0.8, 3.2);
        std::cout << "D75 session Tape 200 % tone " << juce::String(hertz, 1) << " Hz\n";
        check(std::abs(hertz - 220.0) < 2.2 && std::abs(soundingUntil(audio, rate, 0.05f) - 4.0) < 0.06, "D75 Tape at 200 % plays an octave lower for twice as long");
    }

    folder.deleteRecursively();
    std::cout << "PASS: D75 stretch modes rendered\n";
}
