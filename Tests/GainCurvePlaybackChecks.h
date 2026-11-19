#pragma once
// D77: an audio part's gain curve, rendered. A steady tone is rendered plain and with a curve; the level ratio over
// short windows must match the model's total minus nothing (the tone has no level of its own to hide it): at and
// between points, with part gain, at the +24 dB clamp, stretched, reversed, split and trimmed, after undo/redo and
// after save and reopen. Included after AudioProcessPlaybackChecks.h, whose render, tone and import helpers it reuses.
#include "GainCurve.h"

namespace
{
double windowDb(const juce::AudioBuffer<float>& audio, const juce::AudioBuffer<float>& plain, double rate, double at)
{
    const auto from = static_cast<int>((at - 0.01) * rate), count = static_cast<int>(0.02 * rate);
    const auto level = audio.getRMSLevel(0, from, count), reference = plain.getRMSLevel(0, from, count);
    return reference > 0 ? 20.0 * std::log10(std::max(1.0e-9f, level) / reference) : -200.0;
}
void expectDb(const juce::AudioBuffer<float>& audio, const juce::AudioBuffer<float>& plain, double rate, double at, double expected,
              const char* what, double tolerance = 0.15)
{
    const auto got = windowDb(audio, plain, rate, at);
    check(std::abs(got - expected) <= tolerance,
          (juce::String("D77 ") + what + " at " + juce::String(at, 3) + " s: " + juce::String(got, 3) + " dB, expected " + juce::String(expected, 3)).toRawUTF8());
}
// The largest step between two neighbouring samples: a click shows as a jump the tone alone never makes.
float largestStep(const juce::AudioBuffer<float>& audio, double rate, double from, double to)
{
    float worst = 0;
    for (auto i = static_cast<int>(from * rate) + 1; i < std::min(static_cast<int>(to * rate), audio.getNumSamples()); ++i)
        worst = std::max(worst, std::abs(audio.getSample(0, i) - audio.getSample(0, i - 1)));
    return worst;
}
}

void checkGainCurvePlayback()
{
    namespace gc = composer::gainCurve;
    // The pure model first: the scale's ends, interpolation on the scale, held ends, the mapping both ways.
    check(std::abs(gc::positionOf(0) - 0.7) < 1.0e-12 && gc::positionOf(24) == 1.0 && gc::positionOf(-100) == 0.0
          && std::abs(gc::dbOf(gc::positionOf(-12.5)) + 12.5) < 1.0e-9 && std::abs(gc::dbOf(gc::positionOf(7)) - 7) < 1.0e-9, "D77 the line's scale");
    const std::vector<gc::Point> ramp { { 1.0, 0.0, 0.0 }, { 2.0, -12.0, 0.0 } };
    const auto mid = gc::dbOf((gc::positionOf(0) + gc::positionOf(-12)) / 2);
    const auto near = [](double a, double b) { return std::abs(a - b) < 1.0e-9; };
    check(near(gc::totalDbAt(ramp, 0, 0.5), 0) && near(gc::totalDbAt(ramp, 0, 3), -12) && near(gc::totalDbAt(ramp, 0, 1.5), mid)
          && near(gc::totalDbAt(ramp, 6, 3), -6) && near(gc::totalDbAt({ { 0, 30, 0 } }, 6, 0), 24), "D77 interpolation, part gain and clamp");
    gc::Mapping map; map.origin = 10; map.stretch = 2; map.whole = 4; map.reversed = true;
    check(std::abs(map.editOf(1) - 16) < 1.0e-9 && std::abs(map.anchorOf(16) - 1) < 1.0e-9, "D77 a stretched, reversed mapping");
    juce::ValueTree clip("AUDIOCLIP");
    gc::write(clip, { { 2, -3, 0.25 }, { 1, 0, 0 } }, nullptr);
    check(gc::read(clip) == std::vector<gc::Point> { { 1, 0, 0 }, { 2, -3, 0.25 } }, "D77 points round-trip sorted");

    const auto folder = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("D77Playback-" + juce::Uuid().toString());
    folder.createDirectory();
    const double rate = 48000;
    composer::ProjectSession session(folder.getChildFile("Gain"));
    auto* edit = te::Engine::getEngines()[0]->getActiveEdits().getEdits()[0];
    check(session.addAudioTrack().wasOk(), "D77 an audio track");
    check(session.importAudio({ writeToneWave(folder.getChildFile("tone.wav"), rate, 4.0, 440, 0.25f) }, session.selectedTrackIdentity(), 0).wasOk(), "D77 import the tone");
    finishImport(session);
    auto part = onlyAudioPart(session);
    const auto plain = renderBuffer(*edit, rate, 512, 5.0);
    const auto render = [&] { session.syncGainStages(); return renderBuffer(*edit, rate, 512, 5.0); };

    // Points and the line between them (on the scale, as drawn).
    check(session.setGainCurve(part, { { 1.0, 0.0, 0.0 }, { 2.0, -12.0, 0.0 }, { 3.0, -12.0, 0.0 }, { 3.5, 6.0, 0.0 } }).wasOk(), "D77 draw a curve");
    auto audio = render();
    expectDb(audio, plain, rate, 0.5, 0, "before the first point");
    expectDb(audio, plain, rate, 1.5, mid, "half way down the ramp");
    expectDb(audio, plain, rate, 2.5, -12, "on the dip");
    expectDb(audio, plain, rate, 3.8, 6, "after the last point");
    check(largestStep(audio, rate, 0.1, 3.9) <= largestStep(plain, rate, 0.1, 3.9) * 2.0f + 1.0e-4f, "D77 no click at the points");

    // Part gain adds; the curve keeps its levels relative to it; the total stops at +24 dB.
    check(session.setAudioPartGains({ { part, 6.0 } }).wasOk(), "D77 part gain +6 dB");
    audio = render();
    expectDb(audio, plain, rate, 0.5, 6, "part gain before the points");
    expectDb(audio, plain, rate, 2.5, -6, "the dip with part gain");
    expectDb(audio, plain, rate, 1.5, gc::totalDbAt({ { 1.0, 0.0, 0.0 }, { 2.0, -12.0, 0.0 } }, 6, 1.5), "the ramp with part gain");
    check(session.setGainCurve(part, { { 1.0, 30.0, 0.0 } }).wasOk(), "D77 a point past the top");
    audio = render();
    expectDb(audio, plain, rate, 2.0, 24, "the +24 dB clamp");
    check(session.undo() && session.undo(), "D77 undo the clamp and the part gain");
    audio = render();
    expectDb(audio, plain, rate, 2.5, -12, "undo restores the curve");
    check(session.redo(), "D77 redo the part gain");
    check(session.undo(), "D77 undo it again");

    // Stretched to 200 %: the points stay on the audio (source 2.5 s plays at 5.0 s; rendered further out).
    check(session.stretchParts({ part }, 2.0, false).wasOk(), "D77 stretch to 200 %");
    waitForStretch(session, part);
    {
        session.syncGainStages();
        const auto stretched = renderBuffer(*edit, rate, 512, 9.0);
        const auto longPlain = [&] { check(session.setGainCurve(part, {}).wasOk(), "D77 clear for a reference");
                                     session.syncGainStages(); auto r = renderBuffer(*edit, rate, 512, 9.0); check(session.undo(), "D77 the curve back"); return r; }();
        expectDb(stretched, longPlain, rate, 5.0, -12, "stretched: the dip moved with its audio");
        expectDb(stretched, longPlain, rate, 1.0, 0, "stretched: before the ramp");
    }
    check(session.resetStretch({ part }).wasOk(), "D77 reset stretch");
    waitForStretch(session, part);

    // Reversed: the curve mirrors with the audio (source 2.5 s now plays at 4 − 2.5 = 1.5 s).
    check(session.reverseAudioParts({ part }).wasOk(), "D77 reverse");
    waitForStretch(session, part);
    audio = render();
    expectDb(audio, plain, rate, 1.5, -12, "reversed: the dip mirrored", 0.3);
    expectDb(audio, plain, rate, 3.5, 0, "reversed: the start now at the end", 0.3);
    check(session.reverseAudioParts({ part }).wasOk(), "D77 forward again");
    waitForStretch(session, part);

    // Split at 2.25 s (beat 4.5 at 120 bpm): both pieces keep the curve; the level is the same as before.
    check(session.splitParts({ part }, { session.beatAtSeconds(2.25) }, false).wasOk(), "D77 split");
    audio = render();
    expectDb(audio, plain, rate, 1.5, mid, "split: the first piece's ramp");
    expectDb(audio, plain, rate, 2.6, -12, "split: the second piece's dip");
    const auto second = onlyAudioPart(session, 1);
    check(!session.gainCurvePoints(second).empty() && session.gainLanePoints(second).size() == 2, "D77 the second piece shows only its own points");
    check(session.undo(), "D77 undo the split");
    part = onlyAudioPart(session);

    // Trim the start to 1.5 s: the hidden point is kept, the level at the edge is the curve's there.
    check(session.trimPartStart(part, session.beatAtSeconds(1.5)).wasOk(), "D77 trim the start");
    audio = render();
    expectDb(audio, plain, rate, 1.6, gc::totalDbAt(session.gainCurvePoints(part), 0, 1.6), "trimmed: the curve at the edge");
    check(session.gainCurvePoints(part).size() == 4 && session.gainLanePoints(part).size() == 3, "D77 the trimmed-away point is kept");
    check(session.undo(), "D77 undo the trim");
    part = onlyAudioPart(session);

    // The lane editor's view writes back what it read.
    const auto lane = session.gainLanePoints(part);
    check(lane.size() == 4 && session.setGainLanePoints(part, lane).wasOk(), "D77 the lane round-trips");
    const auto after = session.gainCurvePoints(part);
    check(after.size() == 4 && std::abs(after[1].time - 2.0) < 1.0e-6 && std::abs(after[1].db + 12.0) < 1.0e-6, "D77 the lane writes the same points");

    // Save and reopen.
    const auto file = folder.getChildFile("Gain.composer");
    check(session.save(file).wasOk() && session.open(file).wasOk(), "D77 save and reopen");
    edit = te::Engine::getEngines()[0]->getActiveEdits().getEdits()[0];
    part = onlyAudioPart(session);
    check(session.gainCurvePoints(part).size() == 4, "D77 the curve reopens");
    audio = render();
    expectDb(audio, plain, rate, 2.5, -12, "after reopening");
    check(session.resetGainCurves({ part }).wasOk() && session.gainCurvePoints(part).empty(), "D77 Reset Gain Curve");
    audio = render();
    expectDb(audio, plain, rate, 2.5, 0, "after Reset Gain Curve");
    folder.deleteRecursively();
}
