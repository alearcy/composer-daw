#pragma once
#include "ChordMap.h"

namespace composer::chord
{
// D06.3: what the piano roll asks of the harmony model, as plain values: the chord track from notes,
// stacked thirds from a note, strummed starts, folded rows and out-of-chord notes. Positions are beats.

// ---- Chord track from notes ---------------------------------------------------------------------

struct HeldNote
{
    double start = 0, end = 0;
    int pitch = 60;
};

// One chord per harmonic change at the given cell boundaries (ascending; cells are [b[i], b[i+1])).
// A cell's chord is recognised from every note sounding in it. A cell that names no chord but whose
// tones all belong to the chord before it (a melody note over held harmony, a tone held on) extends
// that chord; any other cell without a chord leaves a gap. Equal neighbouring chords merge.
inline std::vector<Event> analyse(const std::vector<HeldNote>& notes, const std::vector<double>& boundaries)
{
    std::vector<Event> result;
    for (size_t i = 0; i + 1 < boundaries.size(); ++i)
    {
        const auto from = boundaries[i], to = boundaries[i + 1];
        if (to <= from + epsilon) continue;
        std::vector<int> pitches;
        for (const auto& n : notes)
            if (n.start < to - epsilon && n.end > from + epsilon) pitches.push_back(n.pitch);
        const bool joins = !result.empty() && std::abs(result.back().end - from) < epsilon;
        const auto found = recognise(pitches);
        if (!found)
        {
            if (joins && !pitches.empty())
            {
                const auto tones = pitchClasses(result.back().chord);
                if (std::all_of(pitches.begin(), pitches.end(), [&tones](int p)
                                { return std::find(tones.begin(), tones.end(), wrap(p)) != tones.end(); }))
                    result.back().end = to;
            }
            continue;
        }
        if (joins && result.back().chord == *found) { result.back().end = to; continue; }
        result.push_back({ 0, from, to, *found });
    }
    return result;
}

// ---- Build a chord from a note ------------------------------------------------------------------

// A diatonic stack stops at the thirteenth: third, fifth, seventh, ninth, eleventh, thirteenth.
inline constexpr int maximumDiatonicSteps = 6;

// The tone above `top`: two scale degrees up (the diatonic third), or one semitone when chromatic.
// Above a tone outside the scale, the lowest scale tone at least a minor third up.
inline int nextStackTone(int top, const Scale& scale, bool chromatic)
{
    if (chromatic) return top + 1;
    if (inScale(scale, top))
    {
        int pitch = top, degrees = 0;
        while (degrees < 2)
            if (inScale(scale, ++pitch)) ++degrees;
        return pitch;
    }
    int pitch = top + 3;
    while (!inScale(scale, pitch)) ++pitch;
    return pitch;
}

// The tones stacked above `source`, lowest first: at most `steps`, never above 127, and never past the
// thirteenth in a diatonic stack.
inline std::vector<int> stackTones(int source, int steps, const Scale& scale, bool chromatic)
{
    std::vector<int> tones;
    if (!chromatic) steps = std::min(steps, maximumDiatonicSteps);
    int top = source;
    for (int i = 0; i < steps; ++i)
    {
        top = nextStackTone(top, scale, chromatic);
        if (top > 127) break;
        tones.push_back(top);
    }
    return tones;
}

// How many stack steps a pointer at `pointerPitch` reaches: every tone at or below it.
inline int stepsReaching(int source, int pointerPitch, const Scale& scale, bool chromatic)
{
    const auto all = stackTones(source, chromatic ? 127 : maximumDiatonicSteps, scale, chromatic);
    return static_cast<int>(std::count_if(all.begin(), all.end(), [pointerPitch](int p) { return p <= pointerPitch; }));
}

// Interval names above a root: P1 m2 M2 m3 M3 P4 TT P5 m6 M6 m7 M7 P8, then m9 M9 m10 M10 P11 A11 P12
// m13 M13 m14 M14 P15; wider intervals restart past the double octave.
inline juce::String intervalName(int semitones)
{
    static const char* simple[] { "P1", "m2", "M2", "m3", "M3", "P4", "TT", "P5", "m6", "M6", "m7", "M7" };
    static const char* compound[] { "P8", "m9", "M9", "m10", "M10", "P11", "A11", "P12", "m13", "M13", "m14", "M14" };
    semitones = std::max(0, semitones);
    if (semitones < 12) return simple[semitones];
    if (semitones < 24) return compound[semitones - 12];
    return semitones == 24 ? juce::String("P15") : intervalName(12 + (semitones - 12) % 12);
}

// The ladder's caption for a diatonic stack of `steps` tones: 3, Triad, 7th, 9th, 11th, 13th.
inline juce::String stepName(int steps)
{
    static const char* names[] { "", "3", "Triad", "7th", "9th", "11th", "13th" };
    return names[std::clamp(steps, 0, maximumDiatonicSteps)];
}

// ---- Strum --------------------------------------------------------------------------------------

struct StrumNote
{
    double start = 0, end = 0;
    int pitch = 60;
};

// The strummed starts, in input order: the notes, sorted by pitch (low to high for an up-strum, high
// to low for a down-strum), start at `anchor`, `anchor + offset`, `anchor + 2 offset`… Ends stay, so a
// later note shortens; it never starts later than `minimum` before its end.
inline std::vector<double> strumStarts(const std::vector<StrumNote>& notes, double anchor, double offset, bool up,
                                       double minimum)
{
    std::vector<size_t> order(notes.size());
    for (size_t i = 0; i < order.size(); ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&notes, up](size_t a, size_t b)
    { return up ? notes[a].pitch < notes[b].pitch : notes[a].pitch > notes[b].pitch; });
    std::vector<double> starts(notes.size());
    for (size_t k = 0; k < order.size(); ++k)
    {
        const auto& n = notes[order[k]];
        starts[order[k]] = std::min(anchor + static_cast<double>(k) * std::max(0.0, offset), n.end - minimum);
    }
    return starts;
}

// ---- Piano-roll rows ----------------------------------------------------------------------------

enum class Fold { off, scale, used };

// The pitch rows the piano roll shows, top to bottom. Scale keeps the tones of every scale in force
// over the shown range, plus any pitch that holds a note (a fold never hides a note); Used keeps the
// pitches that hold notes, every row when there is none.
inline std::vector<int> foldedPitches(Fold fold, const std::vector<Scale>& scales, const std::vector<int>& used)
{
    std::array<bool, 128> keep {};
    for (const auto p : used)
        if (p >= 0 && p < 128) keep[static_cast<size_t>(p)] = true;
    const bool none = std::none_of(keep.begin(), keep.end(), [](bool k) { return k; });
    for (int p = 0; p < 128; ++p)
        if (fold == Fold::off || (fold == Fold::used && none)
            || (fold == Fold::scale && std::any_of(scales.begin(), scales.end(), [p](const Scale& s) { return inScale(s, p); })))
            keep[static_cast<size_t>(p)] = true;
    std::vector<int> rows;
    for (int p = 127; p >= 0; --p)
        if (keep[static_cast<size_t>(p)]) rows.push_back(p);
    return rows;
}

// ---- D68: split a chord into one track per note -------------------------------------------------

// The voice (0 = top) of each note, in the order given, and how many voices there are: the most notes
// sounding at once. Notes are taken in onset order (ties: higher pitch first); a note goes to its rank
// from the top among the notes sounding at its onset, or, while that voice still sounds, to the
// nearest free voice, below first. Notes are never cut, so a voice never overlaps itself.
struct VoiceSplit
{
    std::vector<int> voiceOf;
    int voices = 0;
};
inline VoiceSplit splitVoices(const std::vector<HeldNote>& notes)
{
    const auto count = notes.size();
    std::vector<size_t> order(count);
    for (size_t i = 0; i < count; ++i) order[i] = i;
    std::stable_sort(order.begin(), order.end(), [&notes](size_t a, size_t b)
    {
        if (std::abs(notes[a].start - notes[b].start) >= epsilon) return notes[a].start < notes[b].start;
        return notes[a].pitch > notes[b].pitch;
    });
    std::vector<size_t> position(count);
    for (size_t k = 0; k < count; ++k) position[order[k]] = k;
    const auto soundsAt = [&notes](size_t i, double beat) { return notes[i].start <= beat + epsilon && notes[i].end > beat + epsilon; };
    VoiceSplit result;
    result.voiceOf.assign(count, -1);
    // The voice count is reached at some onset: the notes sounding there, the note itself included.
    for (size_t i = 0; i < count; ++i)
    {
        int sounding = 1;
        for (size_t j = 0; j < count; ++j)
            if (j != i && soundsAt(j, notes[i].start)) ++sounding;
        result.voices = std::max(result.voices, sounding);
    }
    std::vector<double> busyUntil(static_cast<size_t>(result.voices), -std::numeric_limits<double>::infinity());
    for (const auto i : order)
    {
        const auto& n = notes[i];
        int rank = 0;
        for (size_t j = 0; j < count; ++j)
            if (j != i && soundsAt(j, n.start) && (notes[j].pitch > n.pitch || (notes[j].pitch == n.pitch && position[j] < position[i]))) ++rank;
        const auto free = [&](int v) { return v >= 0 && v < result.voices && busyUntil[static_cast<size_t>(v)] <= n.start + epsilon; };
        int voice = -1;
        if (free(rank)) voice = rank;
        for (int v = rank + 1; voice < 0 && v < result.voices; ++v) if (free(v)) voice = v;
        for (int v = rank - 1; voice < 0 && v >= 0; --v) if (free(v)) voice = v;
        if (voice < 0) voice = result.voices - 1; // unreachable: fewer voices sound than there are
        result.voiceOf[i] = voice;
        busyUntil[static_cast<size_t>(voice)] = std::max(busyUntil[static_cast<size_t>(voice)], n.end);
    }
    return result;
}
// ---- D69: scale-constrained pitch quantisation --------------------------------------------------

// D102 addition (2026-11-13): where an out-of-scale note moves.
enum class ScaleDirection { nearest, up, down };

// The pitch on the scale nearest to `pitch` (itself when in the scale); at equal distance the lower
// one. Up and Down take the next scale pitch in that direction. Only MIDI pitches 0-127 are
// candidates, so an edge pitch takes the nearest in-range degree.
inline int toScale(const Scale& scale, int pitch, ScaleDirection direction = ScaleDirection::nearest)
{
    if (inScale(scale, pitch)) return pitch;
    for (int distance = 1; distance < 12; ++distance)
    {
        const bool down = pitch - distance >= 0 && inScale(scale, pitch - distance);
        const bool up = pitch + distance <= 127 && inScale(scale, pitch + distance);
        if (direction == ScaleDirection::up ? up : direction == ScaleDirection::down ? down : (down || up))
            return direction == ScaleDirection::up || (direction == ScaleDirection::nearest && !down) ? pitch + distance : pitch - distance;
    }
    // Up above 127 or down below 0 found nothing that way: the nearest in-range degree.
    return direction == ScaleDirection::nearest ? pitch : toScale(scale, pitch, ScaleDirection::nearest);
}
}
