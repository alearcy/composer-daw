#pragma once
// D71: rendered audio stretch. A 440 Hz tone stretched to 150 % plays for 150 % of its length at the same pitch
// and level, and compressed to 50 % for half; Reset Stretch renders the original length again. The render waits
// for Tracktion's prepared (proxy) audio, as playback does. Included after AudioFadePlaybackChecks.h, whose
// render and import helpers it reuses.

namespace
{
juce::File writeToneWave(const juce::File& file, double rate, double seconds, double hertz, float level)
{
    file.deleteFile();
    juce::AudioBuffer<float> audio(2, static_cast<int>(rate * seconds));
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < audio.getNumSamples(); ++i)
            audio.setSample(c, i, level * static_cast<float>(std::sin(juce::MathConstants<double>::twoPi * hertz * i / rate)));
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> stream(file.createOutputStream().release());
    auto writer = format.createWriterFor(stream, juce::AudioFormatWriterOptions().withSampleRate(rate).withNumChannels(2)
        .withBitsPerSample(32).withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    check(writer != nullptr && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()), "D71 tone written");
    return file;
}
// Rising zero crossings per second over [from, to).
double frequencyOf(const juce::AudioBuffer<float>& audio, double rate, double from, double to)
{
    int crossings = 0;
    const auto first = static_cast<int>(from * rate), last = static_cast<int>(to * rate);
    for (int i = first + 1; i < last; ++i)
        if (audio.getSample(0, i - 1) < 0 && audio.getSample(0, i) >= 0) ++crossings;
    return crossings / (to - from);
}
// The time of the last sample louder than `threshold`.
double soundingUntil(const juce::AudioBuffer<float>& audio, double rate, float threshold)
{
    for (int i = audio.getNumSamples(); --i >= 0;)
        if (std::abs(audio.getSample(0, i)) > threshold) return i / rate;
    return 0;
}
float rmsOf(const juce::AudioBuffer<float>& audio, double rate, double from, double to)
{
    return audio.getRMSLevel(0, static_cast<int>(from * rate), static_cast<int>((to - from) * rate));
}
void waitForStretch(composer::ProjectSession& session, const juce::ValueTree& part)
{
    const auto until = juce::Time::getMillisecondCounterHiRes() + 30000;
    // D75: the stretched audio is a prepared copy; the previous one plays (warpPending) until it is ready.
    const auto pending = [&] { const auto v = session.audioPart(part); return v->preparing || v->warpPending; };
    while (pending() && juce::Time::getMillisecondCounterHiRes() < until)
        juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
    check(!pending(), "D71 the stretched audio is prepared");
}
}

void checkStretchPlayback()
{
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("D71Playback-" + juce::Uuid().toString());
    folder.createDirectory();
    const double rate = 48000, hertz = 440;
    {
        composer::ProjectSession session(folder.getChildFile("Tone"));
        auto& edit = *te::Engine::getEngines()[0]->getActiveEdits().getEdits()[0];
        check(session.addAudioTrack().wasOk(), "D71 an audio track");
        check(session.importAudio({ writeToneWave(folder.getChildFile("tone.wav"), rate, 2.0, hertz, 0.5f) }, session.selectedTrackIdentity(), 0).wasOk(), "D71 import the tone");
        finishImport(session);
        const auto part = onlyAudioPart(session);
        const auto plain = renderBuffer(edit, rate, 512, 4.0);
        const auto plainRms = rmsOf(plain, rate, 0.5, 1.5);
        check(std::abs(frequencyOf(plain, rate, 0.5, 1.5) - hertz) < 2.0 && std::abs(soundingUntil(plain, rate, 0.05f) - 2.0) < 0.01,
              "D71 the plain tone is 440 Hz for two seconds");

        const auto expect = [&](double ratio, const char* what)
        {
            waitForStretch(session, part);
            const auto audio = renderBuffer(edit, rate, 512, 4.0);
            const auto length = 2.0 * ratio;
            const auto frequency = frequencyOf(audio, rate, 0.2 * length, 0.8 * length);
            const auto until = soundingUntil(audio, rate, 0.05f);
            const auto rms = rmsOf(audio, rate, 0.2 * length, 0.8 * length);
            const auto message = juce::String(what) + " (" + juce::String(frequency, 1) + " Hz, sounding until " + juce::String(until, 3)
                               + " s, RMS " + juce::String(rms / plainRms, 2) + " of the plain tone)";
            check(std::abs(frequency - hertz) < hertz * 0.01, ("D71 pitch preserved: " + message).toRawUTF8());
            check(std::abs(until - length) < 0.06, ("D71 length follows the stretch: " + message).toRawUTF8());
            check(std::abs(rms / plainRms - 1.0f) < 0.2f, ("D71 level kept: " + message).toRawUTF8());
        };
        check(session.stretchParts({ part }, 1.5, false).wasOk(), "D71 stretch to 150 %");
        expect(1.5, "150 %");
        check(session.undo() && session.stretchParts({ part }, 0.5, false).wasOk(), "D71 compress to 50 %");
        expect(0.5, "50 %");
        check(session.resetStretch({ part }).wasOk(), "D71 Reset Stretch");
        const auto reset = renderBuffer(edit, rate, 512, 4.0);
        check(std::abs(soundingUntil(reset, rate, 0.05f) - 2.0) < 0.01 && std::abs(frequencyOf(reset, rate, 0.5, 1.5) - hertz) < 2.0,
              "D71 after Reset Stretch the tone renders as imported");
    }
    {
        // How long a minute of stereo audio takes to prepare after a stretch: reported, with a loose budget.
        composer::ProjectSession session(folder.getChildFile("Minute"));
        check(session.addAudioTrack().wasOk(), "D71 a track for the minute");
        check(session.importAudio({ writeToneWave(folder.getChildFile("minute.wav"), rate, 60.0, hertz, 0.5f) }, session.selectedTrackIdentity(), 0).wasOk(), "D71 import a minute");
        finishImport(session);
        const auto part = onlyAudioPart(session);
        const auto started = juce::Time::getMillisecondCounterHiRes();
        check(session.stretchParts({ part }, 1.25, false).wasOk(), "D71 stretch the minute to 125 %");
        waitForStretch(session, part);
        const auto elapsed = juce::Time::getMillisecondCounterHiRes() - started;
        std::cout << "D71 a 60 s stereo part stretched to 125 % was prepared in " << juce::roundToInt(elapsed) << " ms\n";
        // Unoptimised the stretcher took 11 s here; optimised and started at once it takes about 0.6 s alone.
        check(elapsed < 5000, "D71 a minute of audio is prepared within five seconds");
    }
    folder.deleteRecursively();
    std::cout << "PASS: D71 rendered stretch\n";
}
