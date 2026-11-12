#pragma once
#include "ChordMap.h"

namespace composer::chord
{
// D06.2: from harmony to notes. The chord lane stores harmony only; the voicing and the rhythm are
// chosen when chords are written into a track (and by Play via), so the same progression can be
// close for strings and spread for a pad. Pitches are MIDI note numbers, C4 = 60.

enum class Spread { close, drop2, drop3, drop24, open };
enum class RhythmValue { sustain, whole, half, quarter, eighth, sixteenth };
enum class Feel { straight, triplet, dotted };
inline constexpr int spreadCount = 5, rhythmValueCount = 6, feelCount = 3;

// The settings of the Write chords to track dialog, remembered per project.
struct WriteSettings
{
    int inversion = 0;            // 0 = root position … 3; the first chord's, and every locked chord's
    Spread spread = Spread::close;
    int topNote = 72;             // the top voice sits at or below this pitch (C5)
    bool voiceLeading = true;     // each chord takes the inversion closest to the previous one
    bool separateBass = false;    // the bass (the root, or the slash bass) in its own octave
    int bassOctave = 2;           // C2 = 36
    bool doubleRoot = false;      // the root again under the lowest voice
    RhythmValue rhythm = RhythmValue::sustain;
    Feel feel = Feel::straight;
    int gate = 90;                // percent of a grid step, grid values only
    int velocity = 72;
    bool trackPerVoice = false;   // D68: each voice of the written chords on a new track of its own
    bool operator==(const WriteSettings&) const = default;
};

inline WriteSettings clamped(WriteSettings s)
{
    s.inversion = std::clamp(s.inversion, 0, 3);
    s.spread = static_cast<Spread>(std::clamp(static_cast<int>(s.spread), 0, spreadCount - 1));
    s.topNote = std::clamp(s.topNote, 48, 108);
    s.bassOctave = std::clamp(s.bassOctave, 0, 4);
    s.rhythm = static_cast<RhythmValue>(std::clamp(static_cast<int>(s.rhythm), 0, rhythmValueCount - 1));
    s.feel = static_cast<Feel>(std::clamp(static_cast<int>(s.feel), 0, feelCount - 1));
    s.gate = std::clamp(s.gate, 1, 100);
    s.velocity = std::clamp(s.velocity, 1, 127);
    return s;
}

// The length of one rhythm step in beats (quarter notes); 0 for Sustain.
inline double stepBeats(RhythmValue value, Feel feel)
{
    static const double lengths[] { 0.0, 4.0, 2.0, 1.0, 0.5, 0.25 };
    const double base = lengths[static_cast<int>(value)];
    return feel == Feel::triplet ? base * 2.0 / 3.0 : feel == Feel::dotted ? base * 1.5 : base;
}

inline juce::String pitchName(int pitch) { return noteName(wrap(pitch), true) + juce::String(pitch / 12 - 1); }

namespace detail
{
inline void sortUnique(std::vector<int>& pitches)
{
    std::sort(pitches.begin(), pitches.end());
    pitches.erase(std::unique(pitches.begin(), pitches.end()), pitches.end());
}
// The highest pitch of this pitch class strictly below `limit`.
inline int below(int pitchClass, int limit)
{
    int pitch = limit - 1 - wrap(limit - 1 - pitchClass);
    return pitch;
}
// A pitch moved by octaves into 0..127.
inline int inRange(int pitch)
{
    while (pitch > 127) pitch -= 12;
    while (pitch < 0) pitch += 12;
    return pitch;
}
}

// The number of inversions a chord has: one per tone.
inline int inversionCount(const Chord& c) { return static_cast<int>(intervals(c).size()); }

// The upper voices: the chord's tones (the slash bass apart) in the given inversion and spread, as
// high as the top note allows, then `octavesBelow` octaves lower. Ascending.
inline std::vector<int> upperVoices(const Chord& c, int inversion, const WriteSettings& s, int octavesBelow = 0)
{
    auto tones = intervals(c); // ascending from the root; ninths and above pass the octave
    const int count = static_cast<int>(tones.size());
    inversion = std::clamp(inversion, 0, count - 1);
    for (int i = 0; i < inversion; ++i) tones[static_cast<size_t>(i)] += 12;
    for (auto& t : tones) t += wrap(c.root);
    detail::sortUnique(tones);
    const int n = static_cast<int>(tones.size());
    const auto drop = [&tones, n](int fromTop) { if (fromTop <= n) tones[static_cast<size_t>(n - fromTop)] -= 12; };
    // The top voice never drops, so the top-note ceiling holds for every spread.
    switch (s.spread)
    {
        case Spread::close: break;
        case Spread::drop2: if (n >= 3) drop(2); break;
        case Spread::drop3: if (n >= 4) drop(3); break;
        case Spread::drop24: if (n >= 3) drop(2); if (n >= 4) drop(4); break;
        case Spread::open: for (int k = 2; k <= n && n >= 3; k += 2) drop(k); break;
    }
    detail::sortUnique(tones);
    const int top = tones.back();
    // Floor division: the whole stack moves by octaves until its top is the highest at or below topNote.
    int shift = (s.topNote - top) / 12;
    if ((s.topNote - top) % 12 < 0) --shift;
    for (auto& t : tones) t += 12 * (shift - octavesBelow);
    return tones;
}

// How far the voices move from one voicing to the next: the total in semitones and the widest
// single move. Equal sizes pair voice by voice; otherwise each note goes to its nearest neighbour.
struct Movement
{
    int total = 0, widest = 0;
    bool operator<(const Movement& other) const { return total != other.total ? total < other.total : widest < other.widest; }
};
inline Movement movement(const std::vector<int>& from, const std::vector<int>& to)
{
    Movement m;
    const auto count = [&m](int distance) { m.total += distance; m.widest = std::max(m.widest, distance); };
    if (from.empty() || to.empty()) return m;
    if (from.size() == to.size())
    {
        for (size_t i = 0; i < from.size(); ++i) count(std::abs(from[i] - to[i]));
        return m;
    }
    const auto nearest = [](int pitch, const std::vector<int>& others)
    {
        int best = 128;
        for (const auto o : others) best = std::min(best, std::abs(o - pitch));
        return best;
    };
    for (const auto p : to) count(nearest(p, from));
    for (const auto p : from) count(nearest(p, to));
    return m;
}

// The whole voicing: the upper voices plus the doubled root and the bass. A slash chord always has
// its bass under the voices; `separateBass` puts the bass (the root without a slash) in its own
// octave. Pitches outside 0..127 move by octaves into range. Ascending.
inline std::vector<int> withBass(std::vector<int> upper, const Chord& c, const WriteSettings& s)
{
    if (upper.empty()) return upper;
    int lowest = upper.front();
    if (s.doubleRoot)
    {
        lowest = detail::below(wrap(c.root), lowest);
        upper.push_back(lowest);
    }
    const bool slash = c.bass >= 0 && wrap(c.bass) != wrap(c.root);
    if (slash || s.separateBass)
    {
        const int pitchClass = wrap(slash ? c.bass : c.root);
        int pitch = s.separateBass ? 12 * (s.bassOctave + 1) + pitchClass : detail::below(pitchClass, lowest);
        while (pitch >= lowest) pitch -= 12;
        upper.push_back(pitch);
    }
    for (auto& p : upper) p = detail::inRange(p);
    detail::sortUnique(upper);
    return upper;
}

struct Voiced
{
    std::vector<int> upper, all; // the voices that lead, and everything that sounds
};

// One voicing per event, in order. The first chord, every locked chord and every chord without
// voice leading take the explicit inversion; any other takes the inversion (at the top note or an
// octave below) that moves least from the previous chord's upper voices, gaps included.
inline std::vector<Voiced> voiceProgression(const std::vector<Event>& events, const WriteSettings& settings)
{
    const auto s = clamped(settings);
    std::vector<Voiced> result;
    std::vector<int> previous;
    for (const auto& e : events)
    {
        auto upper = upperVoices(e.chord, s.inversion, s);
        if (s.voiceLeading && !e.lockInversion && !previous.empty())
        {
            auto best = movement(previous, upper);
            for (int octave = 0; octave < 2; ++octave)
                for (int inversion = 0; inversion < inversionCount(e.chord); ++inversion)
                {
                    auto candidate = upperVoices(e.chord, inversion, s, octave);
                    const auto cost = movement(previous, candidate);
                    if (cost < best) { best = cost; upper = std::move(candidate); }
                }
        }
        previous = upper;
        result.push_back({ upper, withBass(upper, e.chord, s) });
    }
    return result;
}

// The total movement of the upper voices over a progression, for the dialog's preview.
inline int totalMovement(const std::vector<Voiced>& voiced)
{
    int total = 0;
    for (size_t i = 1; i < voiced.size(); ++i) total += movement(voiced[i - 1].upper, voiced[i].upper).total;
    return total;
}

struct VoicedNote
{
    int pitch = 60;
    double start = 0, length = 1; // beats
    int velocity = 72;
    bool operator==(const VoicedNote&) const = default;
};

// The notes a write produces: Sustain holds each chord for its event, a grid value repeats it over
// the event, each step sounding for the gate's share (the last step ends with the event).
inline std::vector<VoicedNote> render(const std::vector<Event>& events, const WriteSettings& settings)
{
    const auto s = clamped(settings);
    const auto voiced = voiceProgression(events, s);
    const double step = stepBeats(s.rhythm, s.feel);
    std::vector<VoicedNote> notes;
    for (size_t i = 0; i < events.size(); ++i)
    {
        const auto& e = events[i];
        if (e.end <= e.start + epsilon) continue;
        if (step <= 0.0)
        {
            for (const auto pitch : voiced[i].all) notes.push_back({ pitch, e.start, e.end - e.start, s.velocity });
            continue;
        }
        for (int k = 0; e.start + k * step < e.end - epsilon; ++k)
        {
            const double start = e.start + k * step;
            const double length = std::min(step, e.end - start) * s.gate / 100.0;
            for (const auto pitch : voiced[i].all) notes.push_back({ pitch, start, length, s.velocity });
        }
    }
    return notes;
}

// What a write does with the notes already in its range.
enum class Conflict { replace, add };
// A note is in the written range when it starts inside it.
inline bool startsInside(double noteStart, double from, double to) { return noteStart >= from - epsilon && noteStart < to - epsilon; }
// The notes after a write over [from, to): Replace removes the ones that start inside it.
inline std::vector<VoicedNote> written(std::vector<VoicedNote> existing, const std::vector<VoicedNote>& added,
                                       double from, double to, Conflict conflict)
{
    if (conflict == Conflict::replace)
        std::erase_if(existing, [from, to](const VoicedNote& n) { return startsInside(n.start, from, to); });
    existing.insert(existing.end(), added.begin(), added.end());
    return existing;
}

// The span a set of events covers.
inline std::pair<double, double> span(const std::vector<Event>& events)
{
    if (events.empty()) return { 0.0, 0.0 };
    double from = events.front().start, to = events.front().end;
    for (const auto& e : events) { from = std::min(from, e.start); to = std::max(to, e.end); }
    return { from, to };
}
}
