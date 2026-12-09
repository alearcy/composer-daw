#include "ScoreFixtures.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace score
{
std::vector<Fixture> loadFixtures(const juce::File& file)
{
    juce::FileInputStream stream(file);
    juce::MidiFile midi;
    if (! stream.openedOk() || ! midi.readFrom(stream) || midi.getTimeFormat() <= 0)
        return {};
    const double ticksPerQuarterInFile = midi.getTimeFormat();

    std::vector<MeterChange> meters;
    std::optional<KeySignature> key;
    std::vector<std::pair<double, std::pair<int, int>>> meterEvents; // quarter → (numerator, denominator)
    std::vector<Fixture> fixtures;
    for (int t = 0; t < midi.getNumTracks(); ++t)
    {
        Fixture part;
        part.name = file.getFileNameWithoutExtension() + " / " + juce::String(t);
        juce::MidiMessageSequence sequence(*midi.getTrack(t));
        sequence.updateMatchedPairs();
        int id = 0;
        for (auto* holder : sequence)
        {
            const auto& m = holder->message;
            const double quarter = m.getTimeStamp() / ticksPerQuarterInFile;
            if (m.isNoteOn() && holder->noteOffObject != nullptr)
            {
                const double end = holder->noteOffObject->message.getTimeStamp() / ticksPerQuarterInFile;
                part.input.notes.push_back({ id++, quarter, end - quarter, m.getNoteNumber(), m.getVelocity() });
            }
            else if (m.isTrackNameEvent())
                part.name = file.getFileNameWithoutExtension() + " / " + m.getTextFromTextMetaEvent();
            else if (m.isTimeSignatureMetaEvent())
            {
                int numerator = 4, denominator = 4;
                m.getTimeSignatureInfo(numerator, denominator);
                meterEvents.push_back({ quarter, { numerator, denominator } });
            }
            else if (m.isKeySignatureMetaEvent() && ! key)
                key = KeySignature { m.getKeySignatureNumberOfSharpsOrFlats(), ! m.isKeySignatureMajorKey() };
        }
        if (! part.input.notes.empty())
            fixtures.push_back(std::move(part));
    }
    // Meta events are in quarters; meters are in bars.
    std::sort(meterEvents.begin(), meterEvents.end());
    double barStart = 0.0, barLength = 4.0;
    int bar = 0;
    for (const auto& [quarter, meter] : meterEvents)
    {
        while (barStart + barLength <= quarter + 1e-6)
        {
            barStart += barLength;
            ++bar;
        }
        if (! meters.empty() && meters.back().bar == bar)
            meters.back() = { bar, meter.first, meter.second };
        else
            meters.push_back({ bar, meter.first, meter.second });
        barLength = 4.0 * meter.first / meter.second;
    }

    const auto sidecar = file.withFileExtension("json");
    if (sidecar.existsAsFile())
    {
        const auto json = juce::JSON::parse(sidecar);
        if (auto* list = json.getProperty("meters", {}).getArray())
        {
            meters.clear();
            for (const auto& m : *list)
                if (m.size() == 3)
                    meters.push_back({ int(m[0]), int(m[1]), int(m[2]) });
        }
        const auto k = json.getProperty("key", {});
        if (k.isObject())
            key = KeySignature { int(k.getProperty("fifths", 0)), bool(k.getProperty("minor", false)) };
    }
    for (auto& f : fixtures)
    {
        f.input.meters = meters;
        f.input.key = key;
    }
    return fixtures;
}

juce::Array<juce::File> fixtureFiles(const juce::File& directory)
{
    auto files = directory.findChildFiles(juce::File::findFiles, false, "*.mid;*.midi");
    files.sort();
    return files;
}

Input generatedSketch(unsigned seed, int bars, double jitter)
{
    unsigned state = seed * 2654435761u + 1u;
    auto uniform = [&] {
        state = state * 1664525u + 1013904223u;
        return double(state >> 8) / double(1u << 24);
    };
    // The performance has its own random stream, so the played and the quantised sketch are the same music.
    unsigned playState = seed * 40503u + 7u;
    auto play = [&] {
        playState = playState * 1664525u + 1013904223u;
        return double(playState >> 8) / double(1u << 24);
    };
    auto wobble = [&](double amount) { return (play() * 2.0 - 1.0) * amount; };

    Input in;
    in.key = KeySignature { 0, false };
    in.meters = { { 0, 4, 4 } };
    if (bars > 6)
        in.meters.push_back({ 5, 3, 4 }), in.meters.push_back({ 6, 4, 4 });

    static constexpr std::array<std::array<int, 3>, 4> triads { { { 0, 4, 7 }, { 9, 0, 4 }, { 5, 9, 0 }, { 7, 11, 2 } } };
    static const std::vector<std::vector<double>> patterns4 {
        { 1, 1, 1, 1 },          { 1.5, 0.5, 1, 1 },   { 0.5, 0.5, 0.5, 0.5, 2 },
        { 0.75, 0.25, 0.5, 0.5, 1, 1 }, { 1.0 / 3, 1.0 / 3, 1.0 / 3, 1, 2 }, { 0.25, 0.25, 0.25, 0.25, 1, 1, 1 },
        { 1, -0.5, 0.5, 2 } // A negative value is a rest.
    };
    static const std::vector<double> pattern3 { 1, 0.5, 0.5, 1 };
    static constexpr std::array<int, 7> scale { 0, 2, 4, 5, 7, 9, 11 };

    int id = 0;
    auto add = [&](double start, double length, int pitch, double spread) {
        double s = start, l = length;
        if (jitter > 0)
        {
            s += wobble(jitter) + play() * spread;
            l = length * (0.82 + 0.16 * play()) + wobble(jitter * 0.5);
        }
        in.notes.push_back({ id++, std::max(0.0, s), std::max(0.05, l), pitch, 60 + int(uniform() * 40) });
    };

    double barStart = 0;
    int degree = 7 * 5 + 0; // Scale degree index of C5 (octave 5 × 7).
    for (int b = 0; b < bars; ++b)
    {
        const bool threeFour = bars > 6 && b == 5;
        const double length = threeFour ? 3.0 : 4.0;
        const auto& triad = triads[size_t(b % 4)];
        const int root = 36 + triad[0];

        // Left hand.
        if (b % 2 == 0 && ! threeFour)
        {
            const std::array<int, 4> broken { root, root + 7, root + 12 + ((triad[1] - triad[0] + 12) % 12), root + 7 };
            for (int k = 0; k < int(length * 2); ++k)
                add(barStart + k * 0.5, 0.5, broken[size_t(k % 4)], 0);
        }
        else
            for (int p : { root, root + 7, root + 12 + ((triad[1] - triad[0] + 12) % 12) })
                add(barStart, length, p, jitter * 0.4);

        // Right hand.
        const auto& pattern = threeFour ? pattern3 : patterns4[size_t((b * 3 + int(seed)) % int(patterns4.size()))];
        double t = barStart;
        for (double value : pattern)
        {
            if (value < 0)
            {
                t -= value;
                continue;
            }
            degree += int(uniform() * 5.0) - 2;
            degree = std::clamp(degree, 7 * 5 - 3, 7 * 6 + 2);
            int pitch = 12 * (degree / 7 + 1) + scale[size_t(degree % 7)];
            // On a beat, the nearest chord tone.
            if (std::abs(t - std::round(t)) < 1e-9)
                for (int d = 0; d <= 6; ++d)
                {
                    auto isChordTone = [&](int p) { return std::find(triad.begin(), triad.end(), p % 12) != triad.end(); };
                    if (isChordTone(pitch - d)) { pitch -= d; break; }
                    if (isChordTone(pitch + d)) { pitch += d; break; }
                }
            add(t, value, pitch, 0);
            t += value;
        }
        barStart += length;
    }
    return in;
}
}
