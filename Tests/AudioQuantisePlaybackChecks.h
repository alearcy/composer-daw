#pragma once
#include "AudioQuantise.h"
// D73: rendered audio quantise. Short bursts placed off the grid in a file are warped (or sliced) onto it; the
// render's onsets land where the warp map sends them. Included after StretchPlaybackChecks.h, whose render,
// import and wait helpers it reuses.

namespace
{
juce::File writeBurstWave(const juce::File& file, double rate, double seconds, const std::vector<double>& onsets)
{
    file.deleteFile();
    juce::AudioBuffer<float> audio(2, static_cast<int>(rate * seconds));
    audio.clear();
    for (const auto onset : onsets)
    {
        const auto first = static_cast<int>(std::llround(onset * rate));
        for (int i = 0; i < static_cast<int>(rate * 0.03) && first + i < audio.getNumSamples(); ++i)
        {
            const auto value = 0.8f * static_cast<float>(std::exp(-i / (rate * 0.006)) * std::sin(juce::MathConstants<double>::twoPi * 1000.0 * i / rate));
            for (int c = 0; c < 2; ++c) audio.setSample(c, first + i, value);
        }
    }
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> stream(file.createOutputStream().release());
    auto writer = format.createWriterFor(stream, juce::AudioFormatWriterOptions().withSampleRate(rate).withNumChannels(2)
        .withBitsPerSample(32).withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    check(writer != nullptr && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()), "D73 bursts written");
    return file;
}
// Seconds where the signal first rises above `threshold` after at least 50 ms below it.
std::vector<double> onsetsOf(const juce::AudioBuffer<float>& audio, double rate, float threshold)
{
    std::vector<double> found;
    int quiet = static_cast<int>(rate);
    for (int i = 0; i < audio.getNumSamples(); ++i)
    {
        if (std::abs(audio.getSample(0, i)) > threshold)
        {
            if (quiet > rate * 0.05) found.push_back(i / rate);
            quiet = 0;
        }
        else ++quiet;
    }
    return found;
}
void waitForWarp(composer::ProjectSession& session)
{
    const auto until = juce::Time::getMillisecondCounterHiRes() + 30000;
    const auto pending = [&]
    {
        for (const auto& p : session.parts())
            if (p.audio) if (const auto v = session.audioPart(p.identity); v && (v->warpPending || v->preparing)) return true;
        return false;
    };
    while (pending() && juce::Time::getMillisecondCounterHiRes() < until) juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
    check(!pending(), "D73 every warped copy is ready");
}
juce::String listOf(const std::vector<double>& values)
{
    juce::StringArray text;
    for (const auto v : values) text.add(juce::String(v, 4));
    return text.joinIntoString(", ");
}
}

void checkAudioQuantisePlayback()
{
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("D73Playback-" + juce::Uuid().toString());
    folder.createDirectory();
    const double rate = 48000;
    {
        composer::ProjectSession session(folder.getChildFile("Warp"));
        auto& edit = *te::Engine::getEngines()[0]->getActiveEdits().getEdits()[0];
        check(session.addAudioTrack().wasOk(), "D73 an audio track");
        const std::vector<double> played { 0.53, 1.02, 1.47 };
        check(session.importAudio({ writeBurstWave(folder.getChildFile("bursts.wav"), rate, 2.5, played) }, session.selectedTrackIdentity(), 0).wasOk(), "D73 import the bursts");
        finishImport(session);
        const auto part = onlyAudioPart(session);
        const auto plain = onsetsOf(renderBuffer(edit, rate, 512, 3.0), rate, 0.05f);
        check(plain.size() == 3 && std::abs(plain[0] - 0.53) < 1.0e-3 && std::abs(plain[2] - 1.47) < 1.0e-3, "D73 the plain part plays its attacks");
        juce::ignoreUnused(part);

        // The renderer alone: three attacks moved onto the half-second grid.
        const auto source = folder.getChildFile("bursts.wav"), warpedFile = folder.getChildFile("warped.wav");
        const std::vector<composer::audioQuantise::Marker> markers { { 0.53, 0.5 }, { 1.02, 1.0 }, { 1.47, 1.5 } };
        std::atomic<bool> cancel { false };
        std::atomic<float> progress { 0 };
        check(composer::audioQuantise::renderWarp(source, warpedFile, markers, cancel, progress), "D73 the warp renders");
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(warpedFile));
        check(reader != nullptr && reader->lengthInSamples == static_cast<juce::int64>(rate * 2.5), "D73 the warped file keeps the length");
        juce::AudioBuffer<float> warped(2, static_cast<int>(reader->lengthInSamples));
        reader->read(&warped, 0, warped.getNumSamples(), 0, true, true);
        const auto onsets = onsetsOf(warped, rate, 0.05f);
        std::cout << "D73 warped onsets: " << listOf(onsets) << "\n";
        const std::vector<double> expected { 0.5, 1.0, 1.5 };
        check(onsets.size() == 3, "D73 three attacks after the warp");
        for (size_t i = 0; i < onsets.size() && i < 3; ++i)
            check(std::abs(onsets[i] - expected[i]) < 0.002, ("D73 attack on the grid within 2 ms: " + listOf(onsets)).toRawUTF8());
        {
            // Incremental: one marker moved; outside the changed range the new copy is the earlier one, sample for
            // sample, and the moved attack lands exactly. Timed on a minute of audio against a full render.
            const auto movedFile = folder.getChildFile("moved.wav");
            auto movedMarkers = markers;
            movedMarkers[1].warp = 1.02; // back where the attack was played
            const auto [low, high] = composer::audioQuantise::changedRange(markers, movedMarkers, 2.5);
            check(std::abs(low - 0.5) < 1.0e-9 && std::abs(high - 1.5) < 1.0e-9, "D73 the changed range is between the moved marker's neighbours");
            check(composer::audioQuantise::renderWarp(source, movedFile, movedMarkers, cancel, progress, { warpedFile, markers }), "D73 an incremental render");
            std::unique_ptr<juce::AudioFormatReader> movedReader(formats.createReaderFor(movedFile));
            juce::AudioBuffer<float> after(2, static_cast<int>(movedReader->lengthInSamples));
            movedReader->read(&after, 0, after.getNumSamples(), 0, true, true);
            bool same = true;
            for (int i = 0; i < static_cast<int>(rate * 0.24); ++i) same = same && after.getSample(0, i) == warped.getSample(0, i);
            for (int i = static_cast<int>(rate * 1.76); i < after.getNumSamples(); ++i) same = same && after.getSample(0, i) == warped.getSample(0, i);
            check(same, "D73 outside the changed range the copy is unchanged");
            const auto movedOnsets = onsetsOf(after, rate, 0.05f);
            check(movedOnsets.size() == 3 && std::abs(movedOnsets[1] - 1.02) < 1.5 / rate && std::abs(movedOnsets[0] - 0.5) < 1.5 / rate,
                  ("D73 the moved attack lands exactly: " + listOf(movedOnsets)).toRawUTF8());
            std::vector<double> minuteHits;
            for (int i = 0; i < 120; ++i) minuteHits.push_back(0.25 + i * 0.5 + (i % 3) * 0.01);
            const auto minute = writeBurstWave(folder.getChildFile("minute.wav"), rate, 60.0, minuteHits);
            std::vector<composer::audioQuantise::Marker> grid;
            for (int i = 0; i < 120; ++i) grid.push_back({ minuteHits[static_cast<size_t>(i)], 0.25 + i * 0.5 });
            auto started = juce::Time::getMillisecondCounterHiRes();
            check(composer::audioQuantise::renderWarp(minute, folder.getChildFile("minute-full.wav"), grid, cancel, progress), "D73 full render of a minute");
            const auto full = juce::Time::getMillisecondCounterHiRes() - started;
            auto nudged = grid;
            nudged[60].warp += 0.01;
            started = juce::Time::getMillisecondCounterHiRes();
            check(composer::audioQuantise::renderWarp(minute, folder.getChildFile("minute-moved.wav"), nudged, cancel, progress, { folder.getChildFile("minute-full.wav"), grid }),
                  "D73 incremental render of a minute");
            const auto incremental = juce::Time::getMillisecondCounterHiRes() - started;
            std::cout << "D73 a minute of stereo audio: full warp render " << juce::roundToInt(full) << " ms, one marker moved " << juce::roundToInt(incremental) << " ms\n";
            check(incremental < full, "D73 moving one marker renders less than the whole file");
        }
        std::vector<double> detected;
        for (const auto& onset : composer::audioQuantise::detectOnsets(source, false, cancel)) detected.push_back(onset.seconds);
        std::cout << "D73 detected: " << listOf(detected) << "\n";
        check(detected.size() == 3, "D73 three attacks detected");
        for (size_t i = 0; i < detected.size() && i < 3; ++i)
            check(std::abs(detected[i] - played[i]) < 1.0 / rate + 1.0e-9, "D73 detection is sample-exact on a clean attack");

        // Measured, not checked: D71's prepared stretch plays attacks about 0.18 s late at 200 % (see the D73 spec).
        check(session.stretchParts({ part }, 2.0, false).wasOk(), "D73 probe: plain 200 %");
        waitForStretch(session, part);
        std::cout << "D73 plain 200 % onsets: " << listOf(onsetsOf(renderBuffer(edit, rate, 512, 6.0), rate, 0.05f)) << "\n";
        check(session.undo(), "D73 probe undo");
        waitForStretch(session, part);
        // Through the session: detect, Warp quantize to eighths at 120 bpm, render once the copy is prepared.
        check(session.setTempo(120).wasOk() && session.detectTransients({ part }).wasOk(), "D73 detection starts");
        auto until = juce::Time::getMillisecondCounterHiRes() + 20000;
        while (session.detectingTransients(part) && juce::Time::getMillisecondCounterHiRes() < until) juce::MessageManager::getInstance()->runDispatchLoopUntil(20);
        composer::ProjectSession::AudioQuantiseRequest request;
        request.parts = { part };
        request.settings.value = 8;
        int moved = 0;
        check(session.runAudioQuantise(request, moved).wasOk() && moved == 3, "D73 Warp quantize");
        // A graph built while the warped copy is still missing (as playback rebuilds it) must not keep the file
        // as invalid once the copy exists: the composer heard silence after Warp (2026-11-15).
        juce::ignoreUnused(renderBuffer(edit, rate, 512, 0.5));
        waitForWarp(session);
        const auto quantized = onsetsOf(renderBuffer(edit, rate, 512, 3.0), rate, 0.05f);
        std::cout << "D73 Warp render onsets: " << listOf(quantized) << "\n";
        check(quantized.size() == 3, "D73 three attacks after Warp");
        for (size_t i = 0; i < quantized.size() && i < 3; ++i)
            check(std::abs(quantized[i] - expected[i]) < 1.5 / rate, ("D73 Warp lands each attack within one sample: " + listOf(quantized)).toRawUTF8());
        // A D71 stretch on top: the warped copy plays at 200 %; measured only, for the same D71 offset.
        check(session.stretchParts({ part }, 2.0, false).wasOk(), "D73 stretch the warped part to 200 %");
        waitForStretch(session, part);
        const auto doubled = onsetsOf(renderBuffer(edit, rate, 512, 6.0), rate, 0.05f);
        std::cout << "D73 Warp + 200 % onsets: " << listOf(doubled) << "\n";
        check(session.undo() && session.undo(), "D73 back to the plain part");
        waitForStretch(session, part);

        // Slice: separate pieces, each attack on the grid once (no double attack in the crossfades).
        request.slice = true;
        check(session.runAudioQuantise(request, moved).wasOk() && moved == 3, "D73 Slice quantize");
        juce::ignoreUnused(renderBuffer(edit, rate, 512, 0.5)); // a graph built while the pieces' copies are missing
        waitForWarp(session);
        const auto sliced = onsetsOf(renderBuffer(edit, rate, 512, 3.0), rate, 0.05f);
        std::cout << "D73 Slice render onsets: " << listOf(sliced) << "\n";
        check(sliced.size() == 3, "D73 three attacks after Slice, none doubled");
        for (size_t i = 0; i < sliced.size() && i < 3; ++i)
            check(std::abs(sliced[i] - expected[i]) < 1.5 / rate, ("D73 Slice lands each attack within one sample: " + listOf(sliced)).toRawUTF8());
    }
    folder.deleteRecursively();
    std::cout << "PASS: D73 rendered audio quantise\n";
}
