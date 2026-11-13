#pragma once
// D70: rendered fades and crossfades. Each fade shape follows Tracktion's curve sample by sample on a constant
// (DC) file; an Equal gain crossfade of correlated material is level, an Equal power one peaks at +3 dB at its
// middle; a removed crossfade sums; Crossfade Selected Parts on a split never dips; the anti-click setting
// ramps an edge with no fade over 5 ms and, off, leaves the render sample-identical. Included after
// AudioEditingPlaybackChecks.h, whose render and import helpers it reuses.
#include "AudioFades.h"

namespace
{
juce::File writeConstantWave(const juce::File& file, double rate, double seconds, float level)
{
    file.deleteFile();
    juce::AudioBuffer<float> audio(2, static_cast<int>(rate * seconds));
    for (int c = 0; c < 2; ++c) juce::FloatVectorOperations::fill(audio.getWritePointer(c), level, audio.getNumSamples());
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> stream(file.createOutputStream().release());
    auto writer = format.createWriterFor(stream, juce::AudioFormatWriterOptions().withSampleRate(rate).withNumChannels(2)
        .withBitsPerSample(32).withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    check(writer != nullptr && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()), "D70 constant wave written");
    return file;
}
juce::ValueTree onlyAudioPart(composer::ProjectSession& session, int index = 0)
{
    int n = 0;
    for (const auto& p : session.parts()) if (p.audio && n++ == index) return p.identity;
    check(false, "D70 the audio part exists");
    return {};
}
float sampleAt(const juce::AudioBuffer<float>& audio, double rate, double seconds)
{
    return audio.getSample(0, juce::jlimit(0, audio.getNumSamples() - 1, static_cast<int>(std::llround(seconds * rate))));
}
}

void checkAudioFadePlayback()
{
    using Shape = te::AudioFadeCurve::Type;
    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("D70Playback-" + juce::Uuid().toString());
    folder.createDirectory();
    const double rate = 48000;
    const float level = 0.5f;
    {
        composer::ProjectSession session(folder.getChildFile("Shapes"));
        auto& edit = *te::Engine::getEngines()[0]->getActiveEdits().getEdits()[0];
        check(session.addAudioTrack().wasOk(), "D70 an audio track");
        check(session.importAudio({ writeConstantWave(folder.getChildFile("dc.wav"), rate, 4.0, level) }, session.selectedTrackIdentity(), 0).wasOk(), "D70 import DC");
        finishImport(session);
        const auto part = onlyAudioPart(session);
        const auto plain = renderBuffer(edit, rate, 512, 4.0);
        // The track's pan law sets the level a full-scale part renders at; measured where nothing fades.
        const float unity = sampleAt(plain, rate, 2.0);
        check(unity > 0.3f && std::abs(sampleAt(plain, rate, 0.1) - unity) < 1.0e-6, "D70 with no fade the part plays at one level");

        // ---- Each shape, fade in and fade out, against Tracktion's curve ----
        check(session.setAudioFade(part, true, 1.0).wasOk() && session.setAudioFade(part, false, 1.0).wasOk(), "D70 one-second fades");
        for (const auto shape : { Shape::linear, Shape::convex, Shape::concave, Shape::sCurve })
        {
            check(session.setAudioFadeShape({ part }, composer::ProjectSession::FadeEdge::in, shape).wasOk()
                  && session.setAudioFadeShape({ part }, composer::ProjectSession::FadeEdge::out, shape).wasOk(), "D70 set the shape");
            const auto audio = renderBuffer(edit, rate, 512, 4.0);
            float worst = 0;
            for (const auto alpha : { 0.1, 0.25, 0.5, 0.75, 0.9 })
            {
                const auto in = unity * te::AudioFadeCurve::alphaToGainForType(shape, static_cast<float>(alpha));
                const auto out = unity * te::AudioFadeCurve::alphaToGainForType(shape, static_cast<float>(1.0 - alpha));
                worst = std::max({ worst, std::abs(sampleAt(audio, rate, alpha) - in), std::abs(sampleAt(audio, rate, 3.0 + alpha) - out) });
            }
            check(worst < 2.0e-3f, ("D70 the render follows the " + juce::String(static_cast<int>(shape)) + " curve (worst " + juce::String(worst) + ")").toRawUTF8());
            check(std::abs(sampleAt(audio, rate, 2.0) - unity) < 1.0e-6, "D70 full level between the fades");
        }
        check(session.removeAudioFades({ part }).wasOk(), "D70 remove the fades");
        const auto removed = renderBuffer(edit, rate, 512, 4.0);
        float difference = 0;
        for (int i = 0; i < plain.getNumSamples(); ++i) difference = std::max(difference, std::abs(plain.getSample(0, i) - removed.getSample(0, i)));
        check(difference == 0.0f, "D70 with the fades removed the render is sample-identical to the plain part");

        // ---- Crossfades of correlated material: Equal power peaks +3 dB at the middle, Equal gain is level ----
        check(session.splitParts({ part }, { session.beatAtSeconds(2.0) }, false).wasOk(), "D70 split at 2 s");
        const auto right = onlyAudioPart(session, 1);
        check(session.moveParts({ right }, 0, -session.beatAtSeconds(0.5)).wasOk() && std::abs(session.audioPart(right)->overlapInSeconds - 0.5) < 1.0e-6,
              "D70 a 0.5 s overlap");
        auto audio = renderBuffer(edit, rate, 512, 4.0);
        check(std::abs(sampleAt(audio, rate, 1.75) - unity * 2.0f * std::sin(juce::MathConstants<float>::pi / 4)) < 2.0e-3f,
              "D70 Equal power: both sides at -3 dB in the middle");
        check(session.setCrossfadeShape(right, Shape::linear).wasOk(), "D70 Equal gain");
        audio = renderBuffer(edit, rate, 512, 4.0);
        float wander = 0;
        for (double t = 1.5; t <= 2.0; t += 0.01) wander = std::max(wander, std::abs(sampleAt(audio, rate, t) - unity));
        check(wander < 2.0e-3f, ("D70 Equal gain keeps correlated material level through the crossfade (worst " + juce::String(wander) + ")").toRawUTF8());
        check(session.removeAudioFades({ right }).wasOk(), "D70 remove the crossfade");
        audio = renderBuffer(edit, rate, 512, 4.0);
        check(std::abs(sampleAt(audio, rate, 1.75) - 2.0f * unity) < 1.0e-5f && std::abs(sampleAt(audio, rate, 1.25) - unity) < 1.0e-6f,
              "D70 a removed crossfade sums the overlap");
    }
    {
        // ---- Crossfade Selected Parts on a split: no dip, no step ----
        composer::ProjectSession session(folder.getChildFile("Selected"));
        auto& edit = *te::Engine::getEngines()[0]->getActiveEdits().getEdits()[0];
        check(session.addAudioTrack().wasOk(), "D70 an audio track for the split");
        check(session.importAudio({ writeConstantWave(folder.getChildFile("dc2.wav"), rate, 4.0, level) }, session.selectedTrackIdentity(), 0).wasOk(), "D70 import");
        finishImport(session);
        const auto part = onlyAudioPart(session);
        check(session.splitParts({ part }, { session.beatAtSeconds(2.0) }, false).wasOk(), "D70 split");
        check(session.crossfadeAudioParts({ onlyAudioPart(session, 0), onlyAudioPart(session, 1) }).wasOk(), "D70 Crossfade Selected Parts");
        const auto audio = renderBuffer(edit, rate, 512, 4.0);
        const float unity = sampleAt(audio, rate, 1.0);
        float lowest = 1, step = 0;
        for (int i = static_cast<int>(1.9 * rate); i < static_cast<int>(2.1 * rate); ++i)
        {
            lowest = std::min(lowest, audio.getSample(0, i));
            step = std::max(step, std::abs(audio.getSample(0, i) - audio.getSample(0, i - 1)));
        }
        check(lowest >= unity - 1.0e-4f && step < 1.0e-3f, ("D70 the 20 ms crossfade of a split never dips and has no step (lowest "
              + juce::String(lowest) + ", largest step " + juce::String(step) + ")").toRawUTF8());
    }
    {
        // ---- Anti-click: a 5 ms ramp on an edge without a fade; off, the render is unchanged ----
        composer::ProjectSession session(folder.getChildFile("AntiClick"));
        auto& edit = *te::Engine::getEngines()[0]->getActiveEdits().getEdits()[0];
        check(session.addAudioTrack().wasOk(), "D70 an audio track for anti-click");
        check(session.importAudio({ writeConstantWave(folder.getChildFile("dc3.wav"), rate, 1.0, level) }, session.selectedTrackIdentity(),
                                  session.beatAtSeconds(0.5)).wasOk(), "D70 import at 0.5 s");
        finishImport(session);
        const auto off = renderBuffer(edit, rate, 512, 2.0);
        const float unity = sampleAt(off, rate, 1.0);
        check(std::abs(sampleAt(off, rate, 0.5) - unity) < 1.0e-6f && std::abs(sampleAt(off, rate, 0.5 - 1.0 / rate)) < 1.0e-6f,
              "D70 without anti-click the part starts with a step");
        check(session.setAntiClickFades(true).wasOk(), "D70 anti-click on");
        const auto on = renderBuffer(edit, rate, 512, 2.0);
        const auto ms = composer::audioFades::antiClickSeconds;
        check(std::abs(sampleAt(on, rate, 0.5)) < 1.0e-3f && sampleAt(on, rate, 0.5 + ms / 2) > 0.05f && sampleAt(on, rate, 0.5 + ms / 2) < unity - 0.05f
              && std::abs(sampleAt(on, rate, 0.5 + ms + 0.001) - unity) < 1.0e-6f && std::abs(sampleAt(on, rate, 1.5 - ms / 2) - unity) > 0.05f,
              "D70 with anti-click on both edges ramp over 5 ms");
        check(session.setAntiClickFades(false).wasOk(), "D70 anti-click off");
        const auto again = renderBuffer(edit, rate, 512, 2.0);
        float difference = 0;
        for (int i = 0; i < off.getNumSamples(); ++i) difference = std::max(difference, std::abs(off.getSample(0, i) - again.getSample(0, i)));
        check(difference == 0.0f, "D70 with anti-click off the render is sample-identical to before");
    }
    folder.deleteRecursively();
    std::cout << "D70 fades render PASS: four shapes in and out, Equal power and Equal gain crossfades, summed overlap, split crossfade, anti-click\n";
}
