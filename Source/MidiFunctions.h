#pragma once
#include "ChordNotes.h"
#include "Grid.h"
#include "MeterMap.h"
#include <juce_core/juce_core.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <vector>

// D102: the MIDI functions of the drawer (quantize, humanize, transpose, note operator) as pure
// arithmetic over plain values, so the session only collects notes and writes the result. Every
// time is an absolute project position in quarter-note beats.
namespace composer::midifn
{
inline constexpr double tick = 1.0 / 960.0;

struct Note
{
    double start = 0, length = 1;
    int pitch = 60, velocity = 80;
    bool operator==(const Note&) const = default;
};

// ---- Quantize -----------------------------------------------------------------------------------

enum class LengthMode { keep, end, fixed };

struct QuantizeSettings
{
    int value = 16;                           // grid::values; grid::bar for one bar
    grid::Feel feel = grid::Feel::straight;
    double strength = 1.0, swing = 0.0;       // 0..1
    double window = 1.0, deadZone = 0.0;      // 0..1 of half a grid step
    LengthMode length = LengthMode::keep;
    int fixedValue = 8;
    grid::Feel fixedFeel = grid::Feel::straight;
    bool operator==(const QuantizeSettings&) const = default;
};

// The swung grid line nearest to `beat`: every second line of a bar (counted from the bar start)
// moves later by swing × step / 3, so 100 % lands it on the triplet position of the pair.
inline double nearestLine(const std::vector<meter::Change>& changes, int value, grid::Feel feel, double swing, double beat)
{
    meter::Bar containing;
    if (!meter::barAt(changes, beat, containing)) return beat;
    const auto step = grid::step(value, feel, containing.length);
    const auto end = containing.start + containing.length;
    const auto base = std::floor((beat - containing.start) / step + 1.0e-9);
    double best = end, distance = std::abs(end - beat);
    for (int k = static_cast<int>(base) - 1; k <= static_cast<int>(base) + 1; ++k)
    {
        if (k < 0) continue;
        auto line = containing.start + k * step;
        if (line > end - 1.0e-9) continue;
        if (k % 2 == 1) line = std::min(line + swing * step / 3.0, end);
        if (std::abs(line - beat) < distance - 1.0e-12) { best = line; distance = std::abs(line - beat); }
    }
    return best;
}

inline double halfStepAt(const std::vector<meter::Change>& changes, int value, grid::Feel feel, double beat)
{
    meter::Bar containing;
    if (!meter::barAt(changes, beat, containing)) return 0.5;
    return grid::step(value, feel, containing.length) / 2.0;
}

// The first swung grid line strictly after `beat`.
inline double nextLine(const std::vector<meter::Change>& changes, int value, grid::Feel feel, double swing, double beat)
{
    auto probe = beat + tick;
    for (int i = 0; i < 4096; ++i)
    {
        const auto line = nearestLine(changes, value, feel, swing, probe);
        if (line > beat + tick / 2) return line;
        probe += halfStepAt(changes, value, feel, probe);
    }
    return beat + halfStepAt(changes, value, feel, beat) * 2;
}

// `floors` holds each note's earliest allowed start (its part start); a start never goes below it.
// A note outside the window or inside the dead zone keeps its start (and its end unless Fixed).
inline std::vector<Note> quantize(const std::vector<meter::Change>& changes, const QuantizeSettings& s,
                                  std::vector<Note> notes, const std::vector<double>& floors)
{
    for (size_t i = 0; i < notes.size(); ++i)
    {
        auto& note = notes[i];
        const auto floor = i < floors.size() ? floors[i] : 0.0;
        const auto end = note.start + note.length;
        const auto line = nearestLine(changes, s.value, s.feel, s.swing, note.start);
        const auto distance = std::abs(line - note.start);
        const auto half = halfStepAt(changes, s.value, s.feel, note.start);
        const bool caught = distance <= s.window * half + 1.0e-9 && !(s.deadZone > 0 && distance < s.deadZone * half);
        if (caught) note.start = std::max(floor, note.start + s.strength * (line - note.start));
        // Keep: the length stays, so the end follows the start.
        if (s.length == LengthMode::end)
        {
            const auto target = nearestLine(changes, s.value, s.feel, s.swing, end);
            auto newEnd = end + s.strength * (target - end);
            if (newEnd <= note.start + tick / 2) newEnd = nextLine(changes, s.value, s.feel, s.swing, note.start);
            note.length = newEnd - note.start;
        }
        if (s.length == LengthMode::fixed)
        {
            meter::Bar containing;
            const auto barLength = meter::barAt(changes, note.start, containing) ? containing.length : 4.0;
            note.length = grid::step(s.fixedValue, s.fixedFeel, barLength);
        }
        note.length = std::max(tick, note.length);
    }
    return notes;
}

// ---- Humanize -----------------------------------------------------------------------------------

struct HumanizeSettings
{
    bool timing = true, velocity = true, controllers = false, keepChords = true;
    double timingMs = 10;
    int velocityAmount = 8, controllerAmount = 4;
    bool operator==(const HumanizeSettings&) const = default;
};

// Uniform values in [-1, 1] from one seed: the preview keeps them while amounts change.
inline std::vector<double> randoms(juce::int64 seed, size_t count)
{
    juce::Random random(seed);
    std::vector<double> values(count);
    for (auto& v : values) v = random.nextDouble() * 2.0 - 1.0;
    return values;
}

// `beatsPerSecond` is the tempo at each note; `floors` its part start. Lengths are kept.
inline std::vector<Note> humanize(const HumanizeSettings& s, std::vector<Note> notes, const std::vector<double>& floors,
                                  const std::vector<double>& beatsPerSecond, const std::vector<double>& timingRandom,
                                  const std::vector<double>& velocityRandom)
{
    const auto original = notes;
    for (size_t i = 0; i < notes.size(); ++i)
    {
        if (s.timing && i < timingRandom.size())
        {
            // Keep chords together: notes sharing a start take the first such note's offset.
            size_t source = i;
            if (s.keepChords)
                for (size_t j = 0; j < i; ++j)
                    if (std::abs(original[j].start - original[i].start) < 1.0e-6) { source = j; break; }
            const auto bps = i < beatsPerSecond.size() ? beatsPerSecond[i] : 2.0;
            const auto offset = timingRandom[source] * s.timingMs / 1000.0 * bps;
            notes[i].start = std::max(i < floors.size() ? floors[i] : 0.0, original[i].start + offset);
        }
        if (s.velocity && i < velocityRandom.size())
            notes[i].velocity = std::clamp(original[i].velocity + static_cast<int>(std::lround(velocityRandom[i] * s.velocityAmount)), 1, 127);
    }
    return notes;
}

// 7-bit controller points (CC, channel pressure) in [from, to] (part-local beats) get ± amount; times stay.
// `Point` is controller::Point (beat, value); a template keeps this header free of Tracktion.
template <typename Point>
std::vector<Point> humanizePoints(std::vector<Point> points, int amount, double from, double to, const std::vector<double>& random)
{
    for (size_t i = 0; i < points.size() && i < random.size(); ++i)
        if (points[i].beat >= from - 1.0e-9 && points[i].beat <= to + 1.0e-9)
            points[i].value = std::clamp(points[i].value + static_cast<int>(std::lround(random[i] * amount)), 0, 127);
    return points;
}

// ---- Transpose ----------------------------------------------------------------------------------

struct TransposeSettings
{
    int semitones = 0, octaves = 0;
    bool inScale = false;
    bool operator==(const TransposeSettings&) const = default;
};

// N degrees of `scale` from `pitch` (first taken to its nearest degree, D69); may leave 0..127.
inline int byDegrees(const chord::Scale& scale, int pitch, int degrees)
{
    auto p = chord::toScale(scale, pitch);
    const int direction = degrees >= 0 ? 1 : -1;
    for (int moved = 0; moved != degrees;)
    {
        p += direction;
        if (chord::inScale(scale, p)) moved += direction;
    }
    return p;
}

// The new pitches, or nothing when any of them would leave 0..127. `scales` is the scale in force at
// each note (used only in scale mode).
inline std::optional<std::vector<int>> transpose(const TransposeSettings& s, const std::vector<int>& pitches,
                                                 const std::vector<chord::Scale>& scales)
{
    std::vector<int> result;
    result.reserve(pitches.size());
    for (size_t i = 0; i < pitches.size(); ++i)
    {
        const auto scale = i < scales.size() ? scales[i] : chord::Scale {};
        const auto p = (s.inScale ? byDegrees(scale, pitches[i], s.semitones) : pitches[i] + s.semitones) + 12 * s.octaves;
        if (p < 0 || p > 127) return std::nullopt;
        result.push_back(p);
    }
    return result;
}

// ---- Strum (D102 addition) ----------------------------------------------------------------------

struct StrumSettings
{
    bool up = true;
    double ms = 30;   // 0..200 per note
    bool operator==(const StrumSettings&) const = default;
};

// Chords are notes of one group (a part) sharing a start; each is strummed as the D06.3 gesture does
// (chord::strumStarts): ends stay. `beatsPerSecond` is the tempo at each note. Other notes keep their values.
inline std::vector<Note> strum(const StrumSettings& s, std::vector<Note> notes, const std::vector<int>& groups,
                               const std::vector<double>& beatsPerSecond)
{
    std::vector<bool> done(notes.size(), false);
    for (size_t i = 0; i < notes.size(); ++i)
    {
        if (done[i]) continue;
        std::vector<size_t> chord;
        for (size_t j = i; j < notes.size(); ++j)
            if (!done[j] && (j >= groups.size() || i >= groups.size() || groups[j] == groups[i])
                && std::abs(notes[j].start - notes[i].start) < 1.0e-6)
                chord.push_back(j);
        for (auto j : chord) done[j] = true;
        if (chord.size() < 2) continue;
        const auto bps = i < beatsPerSecond.size() ? beatsPerSecond[i] : 2.0;
        const auto offset = std::clamp(s.ms, 0.0, 200.0) / 1000.0 * bps;
        std::vector<chord::StrumNote> input;
        for (auto j : chord) input.push_back({ notes[j].start, notes[j].start + notes[j].length, notes[j].pitch });
        const auto starts = chord::strumStarts(input, notes[i].start, offset, s.up, tick);
        for (size_t k = 0; k < chord.size(); ++k)
        {
            auto& n = notes[chord[k]];
            n.length = input[k].end - starts[k];
            n.start = starts[k];
        }
    }
    return notes;
}

// ---- Legato (D47, moved into the drawer 2026-11-13) --------------------------------------------

// Each note ends at the next later attack of its part (any pitch, in `partNotes`) plus `overlap`, but
// never past the next start of the same pitch; a note with no later attack keeps its length. Notes
// sharing a start reach the same next attack.
inline std::vector<Note> legato(std::vector<Note> notes, const std::vector<Note>& partNotes, double overlap)
{
    constexpr double epsilon = 1.0e-9;
    for (auto& note : notes)
    {
        auto next = std::numeric_limits<double>::max();
        for (const auto& other : partNotes)
            if (other.start > note.start + epsilon) next = std::min(next, other.start);
        if (next == std::numeric_limits<double>::max()) continue;
        auto end = next + overlap;
        for (const auto& other : partNotes)
            if (other.pitch == note.pitch && other.start > note.start + epsilon) end = std::min(end, other.start);
        note.length = end - note.start;
    }
    return notes;
}

// ---- Note operator ------------------------------------------------------------------------------

struct OperatorSettings
{
    bool byGrid = false;
    int count = 4;
    int gridValue = 16;
    grid::Feel gridFeel = grid::Feel::straight;
    double curve = 0;                      // -100..100
    double gate = 1.0;                     // 0.01..1
    double velocityStart = 1.0, velocityEnd = 1.0; // 0.01..2
    bool operator==(const OperatorSettings&) const = default;
};

// Slot lengths (in beats) that fill `length` exactly: equal, or a geometric series whose last slot is
// 2^(-curve/25) times the first. Slots under one tick reduce the count.
inline std::vector<double> slots(double length, int count, double curve)
{
    for (int n = std::clamp(count, 1, 64); n >= 1; --n)
    {
        std::vector<double> result(static_cast<size_t>(n));
        const auto r = n > 1 ? std::pow(std::pow(2.0, -curve / 25.0), 1.0 / (n - 1)) : 1.0;
        double sum = 0;
        for (int k = 0; k < n; ++k) sum += std::pow(r, k);
        for (int k = 0; k < n; ++k) result[static_cast<size_t>(k)] = length * std::pow(r, k) / sum;
        if (*std::min_element(result.begin(), result.end()) >= tick - 1.0e-12 || n == 1) return result;
    }
    return { length };
}

// The repeats of one note; a single element equal to the note means nothing to split.
inline std::vector<Note> split(const Note& note, const OperatorSettings& s, double barLength)
{
    if (note.length < 2 * tick - 1.0e-12) return { note };
    std::vector<double> lengths;
    if (s.byGrid)
    {
        const auto step = grid::step(s.gridValue, s.gridFeel, barLength);
        for (double at = 0; at < note.length - tick + 1.0e-12 && lengths.size() < 4096; at += step)
            lengths.push_back(std::min(step, note.length - at));
        // A remainder under one tick joins the previous slot.
        if (lengths.size() > 1 && lengths.back() < tick - 1.0e-12) { lengths[lengths.size() - 2] += lengths.back(); lengths.pop_back(); }
    }
    else lengths = slots(note.length, s.count, s.curve);
    if (lengths.size() < 2) return { note };
    std::vector<Note> result;
    double at = note.start;
    const auto n = lengths.size();
    for (size_t k = 0; k < n; ++k)
    {
        const auto t = n > 1 ? static_cast<double>(k) / static_cast<double>(n - 1) : 0.0;
        const auto factor = s.velocityStart + (s.velocityEnd - s.velocityStart) * t;
        result.push_back({ at, std::max(tick, lengths[k] * std::clamp(s.gate, 0.01, 1.0)), note.pitch,
                           std::clamp(static_cast<int>(std::lround(note.velocity * factor)), 1, 127) });
        at += lengths[k];
    }
    return result;
}
}
