#pragma once
// D72: rendered reverse, normalise and strip silence. A rising ramp renders falling once reversed and
// sample-identical once reversed back; Normalise Peak brings the rendered peak to the target, Loudness the rendered
// integrated loudness, and Reset Part Gain renders the original again; Strip silence renders the original inside
// its pieces (away from their fades) and silence between them. Included after StretchPlaybackChecks.h, whose
// render, tone and import helpers it reuses.
#include "AudioAnalysis.h"

namespace
{
juce::File writeRampWave(const juce::File& file, double rate, double seconds)
{
    file.deleteFile();
    juce::AudioBuffer<float> audio(2, static_cast<int>(rate * seconds));
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < audio.getNumSamples(); ++i) audio.setSample(c, i, 0.5f * static_cast<float>(i) / static_cast<float>(audio.getNumSamples()));
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> stream(file.createOutputStream().release());
    auto writer = format.createWriterFor(stream, juce::AudioFormatWriterOptions().withSampleRate(rate).withNumChannels(2)
        .withBitsPerSample(32).withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    check(writer != nullptr && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()), "D72 ramp written");
    return file;
}
juce::File writePhrasesWave(const juce::File& file, double rate)
{
    file.deleteFile();
    juce::AudioBuffer<float> audio(2, static_cast<int>(rate * 6.0));
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < audio.getNumSamples(); ++i)
        {
            const auto t = i / rate;
            const bool sounding = (t >= 0.5 && t < 1.5) || (t >= 2.5 && t < 3.5) || (t >= 4.5 && t < 5.5);
            audio.setSample(c, i, sounding ? 0.25f * static_cast<float>(std::sin(juce::MathConstants<double>::twoPi * 440.0 * t)) : 0.0f);
        }
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> stream(file.createOutputStream().release());
    auto writer = format.createWriterFor(stream, juce::AudioFormatWriterOptions().withSampleRate(rate).withNumChannels(2)
        .withBitsPerSample(32).withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    check(writer != nullptr && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()), "D72 phrases written");
    return file;
}
float maxDifference(const juce::AudioBuffer<float>& a, const juce::AudioBuffer<float>& b, double rate, double from, double to)
{
    float worst = 0;
    for (int c = 0; c < std::min(a.getNumChannels(), b.getNumChannels()); ++c)
        for (auto i = static_cast<int>(from * rate); i < std::min({ static_cast<int>(to * rate), a.getNumSamples(), b.getNumSamples() }); ++i)
            worst = std::max(worst, std::abs(a.getSample(c, i) - b.getSample(c, i)));
    return worst;
}
float integratedLufs(const juce::AudioBuffer<float>& audio, double rate, double from, double to)
{
    te::LoudnessMeter meter;
    meter.prepare(rate, audio.getNumChannels(), 4096);
    const auto start = static_cast<int>(from * rate), count = static_cast<int>((to - from) * rate);
    const float* channels[2] { audio.getReadPointer(0, start), audio.getReadPointer(std::min(1, audio.getNumChannels() - 1), start) };
    meter.process(channels, audio.getNumChannels(), count);
    meter.flush();
    return meter.getReadings().integratedLufs;
}
composer::audioAnalysis::Measurement measurePart(composer::ProjectSession& session, const juce::ValueTree& part)
{
    const auto regions = session.audioAnalysisRegions({ part });
    check(regions.size() == 1, "D72 the part has a region");
    std::atomic<bool> cancel { false };
    std::atomic<float> progress { 0 };
    return composer::audioAnalysis::measure(regions.front().second, cancel, progress);
}
}

void checkAudioProcessPlayback()
{
    namespace aa = composer::audioAnalysis;
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("D72Playback-" + juce::Uuid().toString());
    folder.createDirectory();
    const double rate = 48000;
    // ---- Reverse ----
    {
        composer::ProjectSession session(folder.getChildFile("Ramp"));
        auto& edit = *te::Engine::getEngines()[0]->getActiveEdits().getEdits()[0];
        check(session.addAudioTrack().wasOk(), "D72 an audio track");
        check(session.importAudio({ writeRampWave(folder.getChildFile("ramp.wav"), rate, 2.0) }, session.selectedTrackIdentity(), 0).wasOk(), "D72 import the ramp");
        finishImport(session);
        const auto part = onlyAudioPart(session);
        const auto plain = renderBuffer(edit, rate, 512, 3.0);
        // The track's pan law scales the render; the ramp's shape is what is checked.
        const auto unity = sampleAt(plain, rate, 1.0) / 0.25f;
        check(unity > 0.3f && std::abs(sampleAt(plain, rate, 0.5) - 0.125f * unity) < 0.002f && std::abs(sampleAt(plain, rate, 1.5) - 0.375f * unity) < 0.002f,
              "D72 the ramp rises");
        check(session.reverseAudioParts({ part }).wasOk(), "D72 Reverse");
        waitForStretch(session, part);
        const auto reversed = renderBuffer(edit, rate, 512, 3.0);
        float mirror = 0;
        for (double t = 0.01; t < 1.99; t += 0.01) mirror = std::max(mirror, std::abs(sampleAt(reversed, rate, t) - sampleAt(plain, rate, 2.0 - t)));
        check(mirror < 0.001f, ("D72 the reversed ramp is the original backwards (" + juce::String(mirror, 5) + ")").toRawUTF8());
        check(session.reverseAudioParts({ part }).wasOk(), "D72 Reverse again");
        waitForStretch(session, part);
        const auto back = renderBuffer(edit, rate, 512, 3.0);
        check(maxDifference(plain, back, rate, 0, 3) < 1.0e-6f, "D72 a second Reverse renders the original sample for sample");
    }
    // ---- Normalise and Reset Part Gain ----
    {
        composer::ProjectSession session(folder.getChildFile("Normalise"));
        auto& edit = *te::Engine::getEngines()[0]->getActiveEdits().getEdits()[0];
        check(session.addAudioTrack().wasOk(), "D72 an audio track");
        check(session.importAudio({ writeToneWave(folder.getChildFile("tone.wav"), rate, 4.0, 440, 0.25f) }, session.selectedTrackIdentity(), 0).wasOk(), "D72 import the tone");
        finishImport(session);
        const auto part = onlyAudioPart(session);
        const auto plain = renderBuffer(edit, rate, 512, 5.0);
        aa::NormaliseSettings settings;
        auto gains = aa::normaliseGains({ measurePart(session, part) }, settings);
        check(session.setAudioPartGains({ { part, gains[0].db } }).wasOk(), "D72 Normalise Peak -1 dBFS");
        auto audio = renderBuffer(edit, rate, 512, 5.0);
        // The part itself now peaks at -1 dBFS: its measured peak times the gain; the render rises by exactly the gain.
        const auto before = plain.getMagnitude(0, 0, static_cast<int>(4.0 * rate));
        const auto rise = aa::gainToDb(audio.getMagnitude(0, 0, static_cast<int>(4.0 * rate)) / before);
        check(std::abs(aa::gainToDb(measurePart(session, part).peak) + gains[0].db + 1.0) < 0.05 && std::abs(rise - gains[0].db) < 0.05,
              ("D72 the part peaks at -1.0 dBFS and the render rises by the gain (" + juce::String(rise, 3) + " dB)").toRawUTF8());
        const auto plainLufs = integratedLufs(plain, rate, 0, 4.0);
        settings.mode = aa::Mode::loudness;
        gains = aa::normaliseGains({ measurePart(session, part) }, settings);
        check(session.setAudioPartGains({ { part, gains[0].db } }).wasOk(), "D72 Normalise Loudness -23 LUFS");
        audio = renderBuffer(edit, rate, 512, 5.0);
        const auto lufs = integratedLufs(audio, rate, 0, 4.0);
        const auto partLufs = measurePart(session, part).lufs + gains[0].db;
        check(std::abs(partLufs + 23.0) < 0.1 && std::abs((lufs - plainLufs) - gains[0].db) < 0.1,
              ("D72 the part reads -23 LUFS and the render's loudness rises by the gain (" + juce::String(lufs - plainLufs, 2) + " LU)").toRawUTF8());
        check(session.resetAudioPartGain({ part }).wasOk(), "D72 Reset Part Gain");
        audio = renderBuffer(edit, rate, 512, 5.0);
        check(maxDifference(plain, audio, rate, 0, 5) < 1.0e-6f, "D72 Reset Part Gain renders the original");
    }
    // ---- Strip silence ----
    {
        composer::ProjectSession session(folder.getChildFile("Strip"));
        auto& edit = *te::Engine::getEngines()[0]->getActiveEdits().getEdits()[0];
        check(session.addAudioTrack().wasOk(), "D72 an audio track");
        check(session.importAudio({ writePhrasesWave(folder.getChildFile("phrases.wav"), rate) }, session.selectedTrackIdentity(), 0).wasOk(), "D72 import the phrases");
        finishImport(session);
        const auto part = onlyAudioPart(session);
        const auto plain = renderBuffer(edit, rate, 512, 7.0);
        const aa::StripSettings strip;
        const auto kept = aa::keptRanges(measurePart(session, part), 1.0, 6.0, strip);
        check(kept.size() == 3, "D72 three pieces");
        check(session.stripSilence({ { part, kept } }, strip.fadeIn, strip.fadeOut).wasOk(), "D72 Strip silence");
        const auto audio = renderBuffer(edit, rate, 512, 7.0);
        float inside = 0;
        for (const auto& piece : kept)
            inside = std::max(inside, maxDifference(plain, audio, rate, piece.getStart() + strip.fadeIn + 0.001, piece.getEnd() - strip.fadeOut - 0.001));
        check(inside < 1.0e-6f, "D72 inside each piece the render is the original's");
        float gaps = 0;
        double from = 0;
        for (const auto& piece : kept)
        {
            gaps = std::max(gaps, audio.getMagnitude(0, static_cast<int>(from * rate), static_cast<int>((piece.getStart() - from) * rate)));
            from = piece.getEnd();
        }
        check(gaps == 0.0f, "D72 the gaps are silent");
    }
    folder.deleteRecursively();
    std::cout << "PASS: D72 strip silence, normalise, reverse (render)\n";
}
