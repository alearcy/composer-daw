#include "ScoreTranscription.h"

#include <algorithm>
#include <array>
#include <climits>
#include <cmath>
#include <map>
#include <numeric>
#include <set>

namespace score
{
namespace
{
constexpr int tpq = ticksPerQuarter;

// How a span of the bar (one beat, or several beats for a longer tuplet) is divided: `subdivisions` in the time of
// `normal` written units.
struct Grid
{
    int subdivisions = 1;
    double complexity = 0.0;
    bool tuplet = false;
    int normal = 1;
    int beats = 1;
};

struct Beat
{
    int start = 0, length = 0, bar = 0;
    Grid grid;
    int spanStart = 0, spanLength = 0; // The span the grid divides: the beat itself, or the beats a tuplet covers.
};

// A note after quantisation, with its spelling and its place in a voice.
struct QNote
{
    int id = 0, start = 0, end = 0, pitch = 60;
    double originalStart = 0.0, originalEnd = 0.0;
    bool exactEnd = false;
    bool tieIn = false, tieOut = false; // A piece of a note sliced under a texture (see sliceHeld).
    int staff = 0;
    Pitch spelled;
    bool spelledYet = false;
};

struct Chord
{
    int start = 0, end = 0, voice = 0, staff = 0;
    std::vector<int> notes; // Indices into the QNote list, low to high.
    double meanPitch = 0.0;
    bool exactEnd = true;
};

int valueTicks(int value) { return 4 * tpq / value; }

bool express(int ticks, int& value, int& dots)
{
    for (int v : { 1, 2, 4, 8, 16, 32, 64 })
    {
        const int base = valueTicks(v);
        if (ticks == base) { value = v; dots = 0; return true; }
        if (ticks * 2 == base * 3) { value = v; dots = 1; return true; }
    }
    return false;
}

// ----- Bars and beats ----------------------------------------------------------------------------------------------

std::vector<Bar> buildBars(std::vector<MeterChange> meters, int endTick)
{
    std::stable_sort(meters.begin(), meters.end(), [](auto& a, auto& b) { return a.bar < b.bar; });
    if (meters.empty() || meters.front().bar > 0)
        meters.insert(meters.begin(), MeterChange {});
    std::vector<Bar> bars;
    int tick = 0, numerator = 4, denominator = 4;
    size_t next = 0;
    for (int index = 0; tick < endTick || bars.empty(); ++index)
    {
        bool changed = index == 0;
        while (next < meters.size() && meters[next].bar <= index)
        {
            const auto& m = meters[next++];
            const bool validDenominator = m.denominator > 0 && (m.denominator & (m.denominator - 1)) == 0
                                          && m.denominator <= 32;
            const int n = std::clamp(m.numerator, 1, 32), d = validDenominator ? m.denominator : 4;
            changed = changed || n != numerator || d != denominator;
            numerator = n;
            denominator = d;
        }
        Bar bar;
        bar.start = tick;
        bar.numerator = numerator;
        bar.denominator = denominator;
        bar.length = numerator * 4 * tpq / denominator;
        bar.compound = denominator >= 8 && numerator % 3 == 0 && numerator > 3;
        bar.beatLength = (bar.compound ? 3 : 1) * 4 * tpq / denominator;
        bar.meterChange = changed;
        bars.push_back(bar);
        tick += bar.length;
    }
    return bars;
}

std::vector<Grid> candidates(const Bar& bar, const Settings& settings)
{
    const int smallest = valueTicks(std::clamp(settings.smallestValue, 4, 64));
    const int beat = bar.beatLength;
    std::vector<Grid> all;
    if (! bar.compound)
        all = { { 1, 0.0, false, 1 },  { 2, 1.0, false, 2 },  { 4, 2.0, false, 4 },  { 8, 3.0, false, 8 },
                { 16, 4.0, false, 16 }, { 3, 2.5, true, 2 },  { 6, 3.5, true, 4 },   { 5, 4.0, true, 4 },
                { 7, 5.0, true, 4 },    { 12, 4.5, true, 8 } };
    else
        all = { { 1, 0.0, false, 1 }, { 3, 1.0, false, 3 }, { 6, 2.0, false, 6 }, { 12, 3.0, false, 12 },
                { 24, 4.0, false, 24 }, { 2, 2.5, true, 3 }, { 4, 3.5, true, 6 } };
    std::vector<Grid> kept;
    for (const auto& g : all)
    {
        if (beat % g.subdivisions != 0 || (g.tuplet && ! settings.tuplets))
            continue;
        const int unit = beat / g.subdivisions;
        if (unit * g.subdivisions / g.normal >= smallest)
            kept.push_back(g);
    }
    return kept;
}

int beatAt(const std::vector<Beat>& beats, double tick)
{
    auto it = std::upper_bound(beats.begin(), beats.end(), tick, [](double t, const Beat& b) { return t < b.start; });
    return std::max(0, int(it - beats.begin()) - 1);
}

int snapIn(const Beat& beat, const Grid& grid, double tick)
{
    const double unit = double(beat.spanLength) / grid.subdivisions;
    const int k = std::clamp(int(std::lround((tick - beat.spanStart) / unit)), 0, grid.subdivisions);
    return beat.spanStart + int(std::lround(k * unit));
}

// ----- Spelling ----------------------------------------------------------------------------------------------------

// Line of fifths: C = 0, G = 1, … F = -1; each sharp adds 7.
constexpr std::array<int, 7> fifthOfStep { 0, 2, 4, -1, 1, 3, 5 };
constexpr std::array<int, 7> naturalPc { 0, 2, 4, 5, 7, 9, 11 };

int pcOfPosition(int p) { return ((p * 7) % 12 + 12) % 12; }

void stepOfPosition(int p, int& step, int& alter)
{
    static constexpr std::array<int, 7> stepOfResidue { 0, 4, 1, 5, 2, 6, 3 };
    step = stepOfResidue[size_t(((p % 7) + 7) % 7)];
    alter = (p - fifthOfStep[size_t(step)]) / 7;
}

Pitch makePitch(int midi, int step, int alter)
{
    Pitch p;
    p.midi = midi;
    p.step = step;
    p.alter = alter;
    // The letter's natural decides the octave, so B♯3 and C♭4 keep their own octave numbers.
    p.octave = int(std::floor((midi - alter) / 12.0)) - 1;
    return p;
}

std::vector<int> positionsOf(int pc)
{
    std::vector<int> out;
    for (int p = -15; p <= 19; ++p)
        if (pcOfPosition(p) == pc)
            out.push_back(p);
    return out;
}

bool spellFromChord(int midi, double quarter, const std::vector<ChordSymbol>& chords, Pitch& out)
{
    for (const auto& chord : chords)
    {
        if (quarter < chord.start || quarter >= chord.end)
            continue;
        const int rootPc = ((naturalPc[size_t(chord.rootStep)] + chord.rootAlter) % 12 + 12) % 12;
        const int interval = ((midi % 12) - rootPc + 12) % 12;
        for (auto [semitones, degree] : chord.tones)
        {
            if (((semitones % 12) + 12) % 12 != interval)
                continue;
            const int step = (chord.rootStep + degree - 1) % 7;
            int alter = ((midi % 12) - naturalPc[size_t(step)] + 12) % 12;
            if (alter > 6)
                alter -= 12;
            if (std::abs(alter) > 2)
                return false;
            out = makePitch(midi, step, alter);
            return true;
        }
    }
    return false;
}

int keyAlter(int fifths, int step)
{
    static constexpr std::array<int, 7> sharpOrder { 3, 0, 4, 1, 5, 2, 6 }; // F C G D A E B
    for (int i = 0; i < std::abs(fifths) && i < 7; ++i)
    {
        const int s = fifths > 0 ? sharpOrder[size_t(i)] : sharpOrder[size_t(6 - i)];
        if (s == step)
            return fifths > 0 ? 1 : -1;
    }
    return 0;
}

// ----- Rhythm ------------------------------------------------------------------------------------------------------

struct Piece
{
    int start = 0, duration = 0, value = 4, dots = 0, tupletActual = 0, tupletNormal = 0, beat = -1;
};

struct BarContext
{
    const Bar* bar = nullptr;
    std::vector<Grid> grids;             // One per beat of the bar.
    std::vector<int> spanStart, spanEnd; // Per beat, the span its grid divides, relative to the bar.
    int beat() const { return bar->beatLength; }
    int mid() const
    {
        const int beats = bar->length / bar->beatLength;
        if (! ((! bar->compound && beats >= 4 && beats % 2 == 0) || (bar->compound && beats == 4)))
            return -1;
        const int m = bar->length / 2;
        const size_t i = size_t(m / bar->beatLength);
        return spanStart[i] == m ? m : -1; // Never inside a tuplet across the middle.
    }
    size_t beatOf(int t) const { return size_t(std::clamp(t / bar->beatLength, 0, int(grids.size()) - 1)); }
};

bool single(const BarContext& ctx, int a, int b, Piece& piece)
{
    const int length = b - a, beat = ctx.beat();
    const size_t first = ctx.beatOf(a), last = ctx.beatOf(b - 1);
    piece = {};
    piece.start = a;
    piece.duration = length;
    // Inside one tuplet: a tuplet note, unless it fills the tuplet.
    if (ctx.grids[first].tuplet && ctx.spanStart[first] == ctx.spanStart[last])
    {
        const Grid& grid = ctx.grids[first];
        if (length == ctx.spanEnd[first] - ctx.spanStart[first])
            return express(length, piece.value, piece.dots);
        const long written = long(length) * grid.subdivisions;
        if (written % grid.normal != 0 || ! express(int(written / grid.normal), piece.value, piece.dots))
            return false;
        piece.tupletActual = grid.subdivisions;
        piece.tupletNormal = grid.normal;
        piece.beat = ctx.spanStart[first] / beat;
        return true;
    }
    // Otherwise never into or out of a tuplet, and across beats only from a beat.
    for (size_t i = first; i <= last; ++i)
        if (ctx.grids[i].tuplet && (ctx.spanStart[i] < a || ctx.spanEnd[i] > b))
            return false;
    if (! express(length, piece.value, piece.dots))
        return false;
    if (first == last)
        return true;
    if (a % beat != 0)
        return false;
    if (ctx.bar->compound)
        return b % beat == 0 && a % length == 0;
    const int mid = ctx.mid();
    return mid < 0 || a == 0 || ! (a < mid && b > mid);
}

int strength(const BarContext& ctx, int t)
{
    const int beat = ctx.beat();
    if (t == ctx.mid())
        return 1000;
    const size_t i = ctx.beatOf(t);
    const Grid& grid = ctx.grids[i];
    const int from = ctx.spanStart[i], span = ctx.spanEnd[i] - from;
    if (t == from)
        return 900;
    if (grid.beats > 1) // Inside a longer tuplet: only its own points.
        return (t - from) % (span / grid.subdivisions) == 0 ? 800 : 0;
    if (t % beat == 0)
        return 900;
    const bool ternary = ctx.bar->compound != (grid.tuplet && grid.subdivisions % 3 == 0);
    const std::array<int, 10> binaryFirst { 2, 3, 4, 6, 8, 12, 16, 24, 5, 7 }, ternaryFirst { 3, 2, 6, 4, 12, 8, 24, 16, 5, 7 };
    const auto& order = ternary ? ternaryFirst : binaryFirst;
    for (size_t k = 0; k < order.size(); ++k)
        if (beat % order[k] == 0 && (t % beat) % (beat / order[k]) == 0
            && (grid.subdivisions % order[k] == 0 || order[k] % grid.subdivisions == 0 || ! grid.tuplet))
            return 800 - int(k) * 10;
    return 0;
}

void notate(const BarContext& ctx, int a, int b, std::vector<Piece>& out)
{
    if (a >= b)
        return;
    Piece piece;
    if (single(ctx, a, b, piece))
    {
        out.push_back(piece);
        return;
    }
    // Split at the strongest metrical point inside: the middle of the bar, a beat, then the beat's own grid.
    const int beat = ctx.beat();
    int best = -1, bestStrength = -1;
    auto consider = [&](int t) {
        if (t <= a || t >= b)
            return;
        const int s = strength(ctx, t);
        if (s > bestStrength)
        {
            best = t;
            bestStrength = s;
        }
    };
    for (int i = a / beat; i <= (b - 1) / beat; ++i)
    {
        const int from = ctx.spanStart[size_t(i)], to = ctx.spanEnd[size_t(i)];
        consider(from);
        consider(i * beat);
        const int unit = (to - from) / ctx.grids[size_t(i)].subdivisions;
        for (int t = from + unit; t < to; t += unit)
            consider(t);
    }
    consider(ctx.mid());
    if (best < 0)
    {
        // Off every grid point (cannot happen for quantised input): write the largest values that fit.
        int rest = b - a, at = a;
        for (int v : { 1, 2, 4, 8, 16, 32, 64 })
            while (rest >= valueTicks(v))
            {
                out.push_back({ at, valueTicks(v), v, 0, 0, 0, -1 });
                at += valueTicks(v);
                rest -= valueTicks(v);
            }
        if (rest > 0)
            out.push_back({ at, rest, 64, 0, 0, 0, -1 });
        return;
    }
    notate(ctx, a, best, out);
    notate(ctx, best, b, out);
}

// ----- Ottava lines -------------------------------------------------------------------------------------------------

// Notes more than three ledger lines above the staff go an octave (or two) lower under an 8va (15ma) line, and below
// a bass staff an octave higher under 8vb. A line, once begun, runs while its notes stay clear of the other side of
// the staff and while only rests interrupt them.
void markOttavas(Staff& staff)
{
    if (staff.clef == Clef::rhythm)
        return;
    for (int v : { 0, 1 })
    {
        std::vector<Event*> events;
        for (auto& bar : staff.bars)
            for (auto& voice : bar.voices)
                if (voice.index == v)
                    for (auto& e : voice.events)
                        events.push_back(&e);
        // The octaves each note needs, then runs: a run takes in the notes that still need it or fit, across rests
        // shorter than a half note, and writes all of them with the largest shift it needed.
        std::vector<int> need(events.size(), 0);
        for (size_t k = 0; k < events.size(); ++k)
        {
            if (events[k]->rest)
                continue;
            int low = 1000, high = -1000;
            for (const auto& h : events[k]->heads)
            {
                low = std::min(low, staffPosition(h.pitch, staff.clef));
                high = std::max(high, staffPosition(h.pitch, staff.clef));
            }
            if (high >= 16)
                need[k] = (high - 16) / 7 + 1;
            else if (staff.clef == Clef::bass && low <= -8)
                need[k] = -((-8 - low) / 7 + 1);
        }
        // A note stays under the line while it is still above two ledger lines (below, on a bass staff) and fits.
        auto fits = [&](size_t k, int shift) {
            int low = 1000, high = -1000;
            for (const auto& h : events[k]->heads)
            {
                low = std::min(low, staffPosition(h.pitch, staff.clef));
                high = std::max(high, staffPosition(h.pitch, staff.clef));
            }
            if ((shift > 0 && high < 12) || (shift < 0 && low > -4))
                return false;
            for (const auto& h : events[k]->heads)
            {
                const int p = staffPosition(h.pitch, staff.clef, shift);
                if ((shift > 0 && p < -2) || (shift < 0 && p > 10))
                    return false;
            }
            return true;
        };
        for (size_t k = 0; k < events.size();)
        {
            if (need[k] == 0)
            {
                ++k;
                continue;
            }
            int shift = need[k];
            size_t last = k;
            int rests = 0;
            for (size_t j = k + 1; j < events.size(); ++j)
            {
                if (events[j]->rest)
                {
                    rests += events[j]->duration;
                    if (rests >= 2 * tpq)
                        break;
                    continue;
                }
                const int candidate = shift > 0 ? std::max(shift, need[j]) : std::min(shift, need[j]);
                if ((need[j] != 0 && (need[j] > 0) != (shift > 0)) || ! fits(j, candidate))
                    break;
                shift = candidate;
                last = j;
                rests = 0;
            }
            for (size_t j = k; j <= last; ++j)
                events[j]->ottava = shift;
            k = last + 1;
        }
    }
}

// ----- Staves and voices -------------------------------------------------------------------------------------------

void splitHands(std::vector<QNote>& notes)
{
    std::vector<int> order(notes.size());
    std::iota(order.begin(), order.end(), 0);
    std::sort(order.begin(), order.end(), [&](int x, int y) {
        return notes[size_t(x)].start != notes[size_t(y)].start ? notes[size_t(x)].start < notes[size_t(y)].start
                                                                : notes[size_t(x)].pitch < notes[size_t(y)].pitch;
    });
    double left = 48.0, right = 72.0;
    for (size_t i = 0; i < order.size();)
    {
        size_t j = i;
        while (j < order.size() && notes[size_t(order[j])].start == notes[size_t(order[i])].start)
            ++j;
        const size_t n = j - i;
        size_t bestSplit = 0;
        double bestCost = 1e300;
        for (size_t k = 0; k <= n; ++k) // [i, i+k) to the left hand, the rest to the right.
        {
            double cost = 0.0;
            auto handCost = [&](size_t from, size_t to, double centre, bool isLeft) {
                if (from >= to)
                    return;
                const int low = notes[size_t(order[from])].pitch, high = notes[size_t(order[to - 1])].pitch;
                for (size_t m = from; m < to; ++m)
                {
                    const int p = notes[size_t(order[m])].pitch;
                    cost += std::abs(p - centre);
                    // Middle C belongs to either hand; far from it, the side is clear.
                    if (isLeft && p > 64)
                        cost += (p - 64) * 2.0;
                    if (! isLeft && p < 55)
                        cost += (55 - p) * 2.0;
                }
                if (high - low > 16) // Wider than a tenth.
                    cost += 40.0 * (high - low - 16);
            };
            handCost(i, i + k, left, true);
            handCost(i + k, j, right, false);
            if (cost < bestCost)
            {
                bestCost = cost;
                bestSplit = k;
            }
        }
        double leftSum = 0, rightSum = 0;
        for (size_t m = 0; m < n; ++m)
        {
            auto& note = notes[size_t(order[i + m])];
            note.staff = m < bestSplit ? 1 : 0;
            (m < bestSplit ? leftSum : rightSum) += note.pitch;
        }
        if (bestSplit > 0)
            left = 0.7 * left + 0.3 * (leftSum / double(bestSplit));
        if (bestSplit < n)
            right = 0.7 * right + 0.3 * (rightSum / double(n - bestSplit));
        i = j;
    }
}

// A note held while other notes come and go is written as tied pieces in the chords that follow, so it never
// disappears for want of a voice. It applies where two voices cannot hold the texture: more than two distinct ends
// sound at once (a pad changing one note at a time, or a chord whose notes end apart), or an entry joins a note struck within the beat before and
// ends with it (a rolled chord). A legato overlap is left to assignVoices, which cuts it.
void sliceHeld(std::vector<QNote>& notes, int staff, const Settings& settings)
{
    const int tolerance = int(tpq * (0.25 + 0.25 * (1.0 - settings.faithful)));
    std::vector<int> onsets;
    for (const auto& n : notes)
        if (n.staff == staff)
            onsets.push_back(n.start);
    std::sort(onsets.begin(), onsets.end());
    onsets.erase(std::unique(onsets.begin(), onsets.end()), onsets.end());
    auto sameEnd = [&](int a, int b) { return std::abs(a - b) <= tolerance / 2; };
    auto cut = [&](size_t i, int at) {
        QNote rest = notes[i];
        rest.start = at;
        rest.tieIn = true;
        notes[i].end = at;
        notes[i].exactEnd = true;
        notes[i].tieOut = true;
        notes.push_back(rest);
    };
    std::set<int> times(onsets.begin(), onsets.end());
    while (! times.empty())
    {
        const int t = *times.begin();
        times.erase(times.begin());
        const auto after = std::upper_bound(onsets.begin(), onsets.end(), t);
        const int next = after == onsets.end() ? INT_MAX : *after;
        std::vector<size_t> held, group;
        for (size_t i = 0; i < notes.size(); ++i)
        {
            const auto& n = notes[i];
            if (n.staff != staff)
                continue;
            if (n.start == t)
                group.push_back(i);
            // A piece of a sliced texture is never a legato line, but it still releases legato into an onset.
            else if (n.start < t && n.end > t
                     && ! (settings.removeOverlaps
                           && (n.end - t <= tolerance || (! n.tieIn && next != INT_MAX && n.end <= next + tolerance))))
                held.push_back(i);
        }
        if (group.empty())
            continue;
        std::vector<int> ends;
        for (size_t i : held)
            ends.push_back(notes[i].end);
        for (size_t i : group)
            ends.push_back(notes[i].end);
        std::sort(ends.begin(), ends.end());
        int distinct = 0;
        for (size_t k = 0; k < ends.size(); ++k)
            distinct += k == 0 || ! sameEnd(ends[k], ends[k - 1]) ? 1 : 0;
        bool rolled = false;
        for (size_t h : held)
            for (size_t g : group)
                rolled = rolled || (t - notes[h].start <= tpq && sameEnd(notes[h].end, notes[g].end));
        bool sliced = false;
        for (size_t h : held)
            sliced = sliced || notes[h].tieIn;
        const bool texture = distinct > 2 || rolled || sliced;
        if (texture)
            for (size_t h : held)
            {
                cut(h, t);
                group.push_back(notes.size() - 1);
            }
        if (! texture && std::none_of(group.begin(), group.end(), [&](size_t g) { return notes[g].tieIn; }))
            continue;
        // The pieces end together: cut the group at its first release, near ends counting as one.
        int first = INT_MAX;
        for (size_t g : group)
            first = std::min(first, notes[g].end);
        int release = first;
        // A release just after an onset is legato into it.
        const auto onset = std::lower_bound(onsets.begin(), onsets.end(), first);
        if (onset != onsets.begin() && *std::prev(onset) > t && first - *std::prev(onset) <= tolerance)
            release = *std::prev(onset);
        for (size_t g : group)
            if (sameEnd(notes[g].end, first))
                notes[g].end = release;
        first = release;
        bool longer = false;
        for (size_t g : group)
            if (notes[g].end > first)
            {
                cut(g, first);
                longer = true;
            }
        if (longer)
        {
            times.insert(first);
            onsets.insert(std::upper_bound(onsets.begin(), onsets.end(), first), first);
            onsets.erase(std::unique(onsets.begin(), onsets.end()), onsets.end());
        }
    }
}

std::vector<Chord> buildChords(const std::vector<QNote>& notes, int staff)
{
    std::map<std::pair<int, int>, std::vector<int>> groups; // (start, end) → notes
    for (size_t i = 0; i < notes.size(); ++i)
        if (notes[i].staff == staff)
            groups[{ notes[i].start, notes[i].end }].push_back(int(i));
    std::vector<Chord> chords;
    for (auto& [key, members] : groups)
    {
        Chord c;
        c.start = key.first;
        c.end = key.second;
        c.staff = staff;
        std::sort(members.begin(), members.end(), [&](int x, int y) { return notes[size_t(x)].pitch < notes[size_t(y)].pitch; });
        c.notes = members;
        double sum = 0;
        for (int m : members)
        {
            sum += notes[size_t(m)].pitch;
            c.exactEnd = c.exactEnd && notes[size_t(m)].exactEnd;
        }
        c.meanPitch = sum / double(members.size());
        chords.push_back(std::move(c));
    }
    std::sort(chords.begin(), chords.end(), [](const Chord& x, const Chord& y) {
        return x.start != y.start ? x.start < y.start : x.meanPitch > y.meanPitch;
    });
    return chords;
}

void assignVoices(std::vector<Chord>& chords, const Settings& settings)
{
    const int tolerance = int(tpq * (0.25 + 0.25 * (1.0 - settings.faithful)));
    std::array<int, 2> end { INT_MIN, INT_MIN }, previousEnd { INT_MIN, INT_MIN }, last { -1, -1 };
    // The next onset after each chord: a note still sounding when the next one starts, but gone by the one after,
    // is a legato overlap (a sampled legato line), not a second voice.
    std::vector<int> following(chords.size(), INT_MAX);
    for (size_t i = chords.size(); i-- > 0;)
        for (size_t j = i + 1; j < chords.size(); ++j)
            if (chords[j].start > chords[i].start)
            {
                following[i] = chords[j].start;
                break;
            }
    size_t current = 0;
    auto truncatable = [&](int v, const Chord& c) {
        if (end[size_t(v)] <= c.start || last[size_t(v)] < 0)
            return true;
        const Chord& l = chords[size_t(last[size_t(v)])];
        if (! settings.removeOverlaps || l.start >= c.start)
            return false;
        // A small overlap of a played release; a legato overlap even when exact, as sample-library legato lines are
        // programmed that way.
        const int next = following[current] == INT_MAX ? c.end : following[current];
        return (! l.exactEnd && end[size_t(v)] - c.start <= tolerance) || end[size_t(v)] <= next + tolerance;
    };
    for (size_t i = 0; i < chords.size(); ++i)
    {
        current = i;
        Chord& c = chords[i];
        int v = -1;
        // Both voices free: a lower voice still in use keeps the notes nearer its own (a bass line stays a bass line).
        const bool lowerNearer = last[1] >= 0 && last[0] >= 0 && end[1] >= c.start - 4 * tpq
            && std::abs(chords[size_t(last[1])].meanPitch - c.meanPitch) < std::abs(chords[size_t(last[0])].meanPitch - c.meanPitch);
        if (truncatable(0, c) && truncatable(1, c) && lowerNearer)
            v = 1;
        else if (truncatable(0, c))
            v = 0;
        else if (truncatable(1, c))
        {
            v = 1;
            // Keep the upper line in voice 0: a higher chord over a held lower one takes voice 0 from it.
            const int held = last[0];
            if (held >= 0 && c.meanPitch > chords[size_t(held)].meanPitch && end[1] <= chords[size_t(held)].start)
            {
                chords[size_t(held)].voice = 1;
                previousEnd[1] = end[1];
                end[1] = chords[size_t(held)].end;
                last[1] = held;
                end[0] = previousEnd[0];
                last[0] = -1;
                v = 0;
            }
        }
        else
        {
            // A third voice: cut the line that started earlier, or join a chord that began with this one.
            int cut = -1;
            for (int candidate : { 0, 1 })
                if (chords[size_t(last[size_t(candidate)])].start < c.start
                    && (cut < 0 || end[size_t(candidate)] < end[size_t(cut)]))
                    cut = candidate;
            if (cut < 0)
            {
                Chord& host = chords[size_t(last[0])];
                c.voice = -1; // Merged below.
                for (int n : c.notes)
                    host.notes.push_back(n);
                continue;
            }
            v = cut;
        }
        if (end[size_t(v)] > c.start && last[size_t(v)] >= 0)
            chords[size_t(last[size_t(v)])].end = c.start;
        c.voice = v;
        previousEnd[size_t(v)] = end[size_t(v)] > c.start ? c.start : end[size_t(v)];
        end[size_t(v)] = c.end;
        last[size_t(v)] = int(i);
    }
    chords.erase(std::remove_if(chords.begin(), chords.end(), [](const Chord& c) { return c.voice < 0; }), chords.end());
}

void fillGaps(std::vector<Chord>& chords, const Settings& settings)
{
    // A release is looser than an attack: a short rest before the next chord, absolute or in proportion to the
    // note it follows, is read as legato.
    const double clean = 1.0 - settings.faithful;
    for (int v : { 0, 1 })
    {
        Chord* previous = nullptr;
        for (auto& c : chords)
        {
            if (c.voice != v)
                continue;
            const int tolerance = previous == nullptr ? 0
                : int(std::max(tpq * 0.5 * clean, 0.35 * clean * (previous->end - previous->start)));
            if (previous != nullptr && ! previous->exactEnd && c.start > previous->end
                && c.start - previous->end <= tolerance)
                previous->end = c.start;
            previous = &c;
        }
    }
}

void spell(std::vector<QNote>& notes, std::vector<Chord>& chords, const std::vector<Bar>& bars,
           const std::vector<ChordSymbol>& symbols)
{
    auto keyAt = [&](int tick) {
        KeySignature key = bars.front().key;
        for (const auto& bar : bars)
            if (bar.start <= tick)
                key = bar.key;
        return key;
    };
    // Pass 1: chord tones and diatonic notes.
    for (auto& n : notes)
    {
        Pitch p;
        if (spellFromChord(n.pitch, n.originalStart, symbols, p))
        {
            n.spelled = p;
            n.spelledYet = true;
            continue;
        }
        const KeySignature key = keyAt(n.start);
        const int low = key.fifths - 1, high = key.fifths + 5, leadingTone = key.fifths + 8;
        for (int pos : positionsOf(n.pitch % 12))
            if ((pos >= low && pos <= high) || (key.minor && pos == leadingTone))
            {
                int step = 0, alter = 0;
                stepOfPosition(pos, step, alter);
                n.spelled = makePitch(n.pitch, step, alter);
                n.spelledYet = true;
                break;
            }
    }
    // Pass 2: chromatic notes, nearest to the key on the line of fifths, never sharing a letter with the neighbour
    // they lead to (C♯–D, not D♭–D) or come from.
    for (int v : { 0, 1 })
        for (int staff : { 0, 1 })
        {
            std::vector<const Chord*> line;
            for (const auto& c : chords)
                if (c.voice == v && c.staff == staff)
                    line.push_back(&c);
            for (size_t i = 0; i < line.size(); ++i)
                for (int index : line[i]->notes)
                {
                    auto& n = notes[size_t(index)];
                    if (n.spelledYet)
                        continue;
                    auto neighbourStep = [&](size_t other) {
                        for (int m : line[other]->notes)
                        {
                            const auto& o = notes[size_t(m)];
                            if (o.spelledYet && o.pitch != n.pitch && std::abs(o.pitch - n.pitch) <= 2)
                                return o.spelled.step;
                        }
                        return -1;
                    };
                    const int nextStep = i + 1 < line.size() ? neighbourStep(i + 1) : -1;
                    const int previousStep = i > 0 ? neighbourStep(i - 1) : -1;
                    const double centre = keyAt(n.start).fifths + 2.0;
                    double bestScore = 1e9;
                    int bestPos = 0;
                    for (int pos : positionsOf(n.pitch % 12))
                    {
                        int step = 0, alter = 0;
                        stepOfPosition(pos, step, alter);
                        if (std::abs(alter) > 2)
                            continue;
                        const double score = std::abs(pos - centre) + (step == nextStep ? 10.0 : 0.0)
                                             + (step == previousStep ? 5.0 : 0.0);
                        if (score < bestScore)
                        {
                            bestScore = score;
                            bestPos = pos;
                        }
                    }
                    int step = 0, alter = 0;
                    stepOfPosition(bestPos, step, alter);
                    n.spelled = makePitch(n.pitch, step, alter);
                    n.spelledYet = true;
                }
        }
}
} // namespace

int writtenTicks(int value, int dots)
{
    const int base = valueTicks(value);
    return dots == 0 ? base : base * 3 / 2;
}

KeySignature inferKey(const std::vector<SourceNote>& notes)
{
    static constexpr std::array<double, 12> major { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
    static constexpr std::array<double, 12> minor { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
    std::array<double, 12> weight {};
    for (const auto& n : notes)
        weight[size_t(((n.pitch % 12) + 12) % 12)] += std::max(0.0, n.length);
    if (std::accumulate(weight.begin(), weight.end(), 0.0) <= 0.0)
        return {};
    auto correlation = [&](const std::array<double, 12>& profile, int tonic) {
        double mx = 0, my = 0;
        for (int i = 0; i < 12; ++i)
        {
            mx += weight[size_t(i)];
            my += profile[size_t(i)];
        }
        mx /= 12;
        my /= 12;
        double sxy = 0, sxx = 0, syy = 0;
        for (int i = 0; i < 12; ++i)
        {
            const double x = weight[size_t((i + tonic) % 12)] - mx, y = profile[size_t(i)] - my;
            sxy += x * y;
            sxx += x * x;
            syy += y * y;
        }
        return sxx > 0 && syy > 0 ? sxy / std::sqrt(sxx * syy) : 0.0;
    };
    double best = -2.0;
    int bestTonic = 0;
    bool bestMinor = false;
    for (int tonic = 0; tonic < 12; ++tonic)
        for (bool isMinor : { false, true })
        {
            const double r = correlation(isMinor ? minor : major, tonic);
            if (r > best + 1e-12)
            {
                best = r;
                bestTonic = tonic;
                bestMinor = isMinor;
            }
        }
    const int majorPc = bestMinor ? (bestTonic + 3) % 12 : bestTonic;
    int fifths = 0;
    for (int p = 0; p <= 6; ++p)
        if (pcOfPosition(p) == majorPc) { fifths = p; break; }
        else if (pcOfPosition(-p) == majorPc) { fifths = -p; break; }
    return { fifths, bestMinor };
}

Score transcribe(const Input& input, const Settings& settings)
{
    Score score;
    score.key = input.key ? *input.key : inferKey(input.notes);
    const double faithful = std::clamp(settings.faithful, 0.0, 1.0);
    const int smallest = valueTicks(std::clamp(settings.smallestValue, 4, 64));

    // Short notes go before they can pull the grid.
    std::vector<SourceNote> kept;
    // Measured against the shortest note the grids can write: a septuplet of the smallest value when tuplets are on.
    const double shortest = (settings.tuplets ? smallest * 4.0 / 7.0 : smallest) * (0.25 + 0.35 * (1.0 - faithful));
    for (const auto& n : input.notes)
    {
        if (settings.removeShortNotes && n.length * tpq < shortest)
            score.removed.push_back(n.id);
        else
            kept.push_back(n);
    }

    double lastEnd = 0.0;
    for (const auto& n : kept)
        lastEnd = std::max(lastEnd, (n.start + std::max(0.0, n.length)) * tpq);
    const int asked = int(std::ceil(input.length * tpq));
    auto bars = buildBars(input.meters, std::max(int(std::ceil(lastEnd)) + 1, asked));
    std::vector<Beat> beats;
    std::vector<std::vector<Grid>> barCandidates;
    for (size_t b = 0; b < bars.size(); ++b)
    {
        barCandidates.push_back(candidates(bars[b], settings));
        for (int t = 0; t < bars[b].length; t += bars[b].beatLength)
        {
            const int length = std::min(bars[b].beatLength, bars[b].length - t);
            beats.push_back({ bars[b].start + t, length, int(b), {}, bars[b].start + t, length });
        }
    }

    // Choose each beat's grid: the simplest exact one, else the best fit for its onsets and ends, weighed against
    // how hard it reads. `faithful` sets that weight.
    struct Time
    {
        double tick;
        double weight;
        bool onset;
    };
    std::vector<std::vector<Time>> times(beats.size());
    const double shift = smallest / 2.0;
    for (const auto& n : kept)
    {
        const double s = n.start * tpq, e = (n.start + std::max(0.0, n.length)) * tpq;
        times[size_t(beatAt(beats, s + shift))].push_back({ s, 1.0, true });
        times[size_t(beatAt(beats, e + shift))].push_back({ e, 0.5, false });
    }
    const double lambda = 0.1 * std::pow(0.01, faithful);
    struct Fit
    {
        bool exact = true;
        double cost = 0.0, complexity = 0.0;
    };
    // How well `grid` over [start, start + length) holds `span`'s times: exact, or its cost.
    auto fit = [&](const std::vector<const Time*>& span, int start, int length, const Grid& grid, Fit& out) {
        Beat b;
        b.spanStart = start;
        b.spanLength = length;
        double error = 0.0, worst = 0.0;
        int collisions = 0, previousSnap = INT_MIN, onsets = 0;
        double previousOnset = 0.0;
        for (const Time* t : span)
        {
            const int snap = snapIn(b, grid, t->tick);
            const double d = std::abs(t->tick - snap);
            worst = std::max(worst, d);
            error += t->weight * (d / tpq) * (d / tpq);
            if (t->onset)
            {
                ++onsets;
                if (snap == previousSnap && t->tick - previousOnset > smallest / 2.0)
                    ++collisions;
                previousSnap = snap;
                previousOnset = t->tick;
            }
        }
        // Releases alone never make a tuplet: it takes two notes starting in it.
        if (length % grid.subdivisions != 0 || (grid.tuplet && onsets < 2))
            return false;
        out.exact = worst <= 1.0;
        out.cost = error + 0.5 * collisions + lambda * grid.complexity;
        out.complexity = grid.complexity;
        return true;
    };
    // The better of two fits: the simplest exact one, else the cheaper.
    auto better = [](const Fit& x, const Fit& y) {
        if (x.exact != y.exact)
            return x.exact;
        return x.exact ? x.complexity < y.complexity - 1e-12 : x.cost < y.cost - 1e-12;
    };
    std::vector<Fit> chosen(beats.size());
    for (size_t i = 0; i < beats.size(); ++i)
    {
        auto& beat = beats[i];
        const auto& options = barCandidates[size_t(beat.bar)];
        beat.grid = options.front();
        if (times[i].empty())
            continue;
        std::sort(times[i].begin(), times[i].end(), [](const Time& x, const Time& y) { return x.tick < y.tick; });
        std::vector<const Time*> span;
        for (const auto& t : times[i])
            span.push_back(&t);
        bool any = false;
        for (const auto& grid : options)
        {
            Fit f;
            if (! fit(span, beat.start, beat.length, grid, f))
                continue;
            if (! any || better(f, chosen[i]))
            {
                chosen[i] = f;
                beat.grid = grid;
                any = true;
            }
        }
    }

    // Longer tuplets: quarter-note triplets over two beats, half-note triplets over a bar of four, where they hold
    // the notes better than the beats' own grids.
    if (settings.tuplets)
        for (size_t i = 0; i < beats.size();)
        {
            const Bar& bar = bars[size_t(beats[i].bar)];
            const int count = bar.length / bar.beatLength;
            size_t next = i + 1;
            while (next < beats.size() && beats[next].bar == beats[i].bar)
                ++next;
            if (! bar.compound && bar.length % bar.beatLength == 0)
                for (int width : { 2, 4 })
                {
                    if (width > count || (width == 4 && count != 4))
                        continue;
                    const Grid grid { 3, width == 2 ? 2.0 : 2.2, true, 2, width };
                    if (bar.beatLength * width / 2 < valueTicks(std::clamp(settings.smallestValue, 4, 64)))
                        continue;
                    for (int k = 0; k + width <= count; k += width)
                    {
                        const size_t from = i + size_t(k);
                        std::vector<const Time*> span;
                        Fit current;
                        current.cost = current.complexity = 0.0;
                        for (size_t j = from; j < from + size_t(width); ++j)
                        {
                            for (const auto& t : times[j])
                                span.push_back(&t);
                            current.exact = current.exact && chosen[j].exact;
                            current.cost += chosen[j].cost;
                            current.complexity += chosen[j].complexity;
                        }
                        std::sort(span.begin(), span.end(), [](const Time* x, const Time* y) { return x->tick < y->tick; });
                        Fit f;
                        if (span.empty() || ! fit(span, beats[from].start, bar.beatLength * width, grid, f) || ! better(f, current))
                            continue;
                        for (size_t j = from; j < from + size_t(width); ++j)
                        {
                            beats[j].grid = grid;
                            beats[j].spanStart = beats[from].start;
                            beats[j].spanLength = bar.beatLength * width;
                            chosen[j] = f;
                            chosen[j].cost = f.cost / width;
                            chosen[j].complexity = f.complexity / width;
                        }
                    }
                }
            i = next;
        }

    // Quantise.
    std::vector<QNote> notes;
    for (const auto& n : kept)
    {
        QNote q;
        q.id = n.id;
        q.pitch = std::clamp(n.pitch, 0, 127);
        q.originalStart = n.start;
        q.originalEnd = n.start + std::max(0.0, n.length);
        const double s = n.start * tpq, e = q.originalEnd * tpq;
        const auto& sb = beats[size_t(beatAt(beats, s + shift))];
        const auto& eb = beats[size_t(beatAt(beats, e + shift))];
        q.start = snapIn(sb, sb.grid, s);
        q.end = snapIn(eb, eb.grid, e);
        q.exactEnd = std::abs(e - q.end) <= 1.0;
        if (q.end <= q.start)
        {
            const auto& at = beats[size_t(beatAt(beats, q.start))];
            q.end = q.start + at.spanLength / at.grid.subdivisions;
        }
        notes.push_back(q);
    }

    // Staves.
    ClefChoice clef = settings.clef;
    if (clef == ClefChoice::automatic)
    {
        // The clef with fewer ledger lines (ottava lines left aside). A grand staff for a keyboard texture (a bass
        // under the other notes, more than an octave apart, at a fifth of the onsets) that one clef cannot hold;
        // never for a melodic part. Alto and tenor clefs depend on the instrument, so they are chosen by hand.
        static constexpr std::array<int, 12> stepOfPc { 0, 0, 1, 1, 2, 3, 3, 4, 4, 5, 5, 6 };
        double treble = 0, bass = 0;
        for (const auto& n : notes)
        {
            const int diatonic = (n.pitch / 12 - 1) * 7 + stepOfPc[size_t(n.pitch % 12)];
            auto ledgers = [](int position) {
                position = position > 15 ? 15 : position < -7 ? -7 : position; // An ottava line takes over.
                return position < -1 ? -position / 2 : position > 9 ? (position - 8) / 2 : 0;
            };
            treble += ledgers(diatonic - 30);
            bass += ledgers(diatonic - 18);
        }
        std::set<int> starts;
        for (const auto& n : notes)
            starts.insert(n.start);
        int onsets = 0, wide = 0;
        for (int t : starts)
        {
            int low = 128, high = -1, sounding = 0;
            for (const auto& n : notes)
                if (n.start <= t && n.end > t)
                {
                    low = std::min(low, n.pitch);
                    high = std::max(high, n.pitch);
                    ++sounding;
                }
            ++onsets;
            wide += sounding >= 2 && high - low > 12 ? 1 : 0;
        }
        const double count = std::max<size_t>(1, notes.size());
        const double single = std::min(treble, bass);
        const auto below = std::count_if(notes.begin(), notes.end(), [](const QNote& n) { return n.pitch < 60; });
        const bool bothSides = below * 10 >= long(notes.size()) && below * 10 <= 9 * long(notes.size());
        if (wide * 5 >= onsets && onsets > 0 && single / count > 0.25 && bothSides)
            clef = ClefChoice::grand;
        else
            clef = treble <= bass ? ClefChoice::treble : ClefChoice::bass;
    }
    if (clef == ClefChoice::grand)
    {
        if (settings.handSplit > 0)
            for (auto& note : notes)
                note.staff = note.pitch >= settings.handSplit ? 0 : 1;
        else
            splitHands(notes);
        score.staves = { Staff { Clef::treble, {} }, Staff { Clef::bass, {} } };
    }
    else
    {
        const Clef single = clef == ClefChoice::bass ? Clef::bass
                          : clef == ClefChoice::alto ? Clef::alto
                          : clef == ClefChoice::tenor ? Clef::tenor
                          : clef == ClefChoice::rhythm ? Clef::rhythm
                                                       : Clef::treble;
        score.staves = { Staff { single, {} } };
        if (single == Clef::rhythm)
            for (auto& n : notes)
                n.pitch = 71; // One line: what is left is the rhythm.
    }

    // Notes struck together and released almost together end together: their lengths differ by the hand, not by
    // intent. An exact end is kept.
    {
        std::map<std::pair<int, int>, std::vector<size_t>> struck; // (staff, start) → notes
        for (size_t i = 0; i < notes.size(); ++i)
            struck[{ notes[i].staff, notes[i].start }].push_back(i);
        for (auto& [key, group] : struck)
        {
            const auto longest = *std::max_element(group.begin(), group.end(), [&](size_t x, size_t y) {
                return notes[x].originalEnd < notes[y].originalEnd;
            });
            const double span = notes[longest].originalEnd - notes[longest].originalStart;
            const double tolerance = (0.15 + 0.25 * (1.0 - faithful)) * span;
            for (size_t i : group)
                if (! notes[i].exactEnd && notes[longest].originalEnd - notes[i].originalEnd <= tolerance)
                    notes[i].end = notes[longest].end;
        }
    }

    std::vector<Chord> chords;
    for (size_t staff = 0; staff < score.staves.size(); ++staff)
    {
        sliceHeld(notes, int(staff), settings);
        auto staffChords = buildChords(notes, int(staff));
        assignVoices(staffChords, settings);
        fillGaps(staffChords, settings);
        chords.insert(chords.end(), staffChords.begin(), staffChords.end());
    }
    for (auto& c : chords)
        std::sort(c.notes.begin(), c.notes.end(), [&](int x, int y) { return notes[size_t(x)].pitch < notes[size_t(y)].pitch; });
    for (auto& bar : bars)
    {
        bar.key = score.key;
        for (const auto& change : input.keys)
            if (change.bar <= int(&bar - bars.data()))
                bar.key = change.key;
    }
    spell(notes, chords, bars, input.chords);

    // Bars to the end of the last written note.
    int end = 0;
    for (const auto& c : chords)
        end = std::max(end, c.end);
    end = std::max(end, asked);
    while (bars.size() > 1 && bars[bars.size() - 2].start + bars[bars.size() - 2].length >= end)
        bars.pop_back();
    score.bars = bars;

    // Notate each staff, bar and voice.
    std::map<int, WrittenRef> written;
    for (size_t staff = 0; staff < score.staves.size(); ++staff)
    {
        auto& out = score.staves[staff];
        out.bars.resize(bars.size());
        for (size_t b = 0; b < bars.size(); ++b)
        {
            const Bar& bar = bars[b];
            BarContext ctx;
            ctx.bar = &bar;
            for (const auto& beat : beats)
                if (beat.bar == int(b))
                {
                    ctx.grids.push_back(beat.grid);
                    ctx.spanStart.push_back(beat.spanStart - bar.start);
                    ctx.spanEnd.push_back(beat.spanStart + beat.spanLength - bar.start);
                }
            const int barEnd = bar.start + bar.length;
            for (int v : { 0, 1 })
            {
                std::vector<const Chord*> inBar;
                for (const auto& c : chords)
                    if (c.staff == int(staff) && c.voice == v && c.start < barEnd && c.end > bar.start)
                        inBar.push_back(&c);
                if (v == 1 && inBar.empty())
                    continue;
                Voice voice;
                voice.index = v;
                auto addRest = [&](int a, int z) {
                    if (a >= z)
                        return;
                    if (a == 0 && z == bar.length)
                    {
                        Event e;
                        e.start = 0;
                        e.duration = bar.length;
                        e.value = 1;
                        e.rest = e.wholeBarRest = true;
                        voice.events.push_back(e);
                        return;
                    }
                    std::vector<Piece> pieces;
                    notate(ctx, a, z, pieces);
                    for (const auto& p : pieces)
                    {
                        Event e;
                        e.start = p.start;
                        e.duration = p.duration;
                        e.value = p.value;
                        e.dots = p.dots;
                        e.tupletActual = p.tupletActual;
                        e.tupletNormal = p.tupletNormal;
                        e.tupletGroup = p.beat;
                        e.rest = true;
                        voice.events.push_back(e);
                    }
                };
                int cursor = 0;
                for (const Chord* c : inBar)
                {
                    const int a = std::max(c->start, bar.start) - bar.start, z = std::min(c->end, barEnd) - bar.start;
                    addRest(cursor, a);
                    std::vector<Piece> pieces;
                    notate(ctx, a, z, pieces);
                    for (size_t k = 0; k < pieces.size(); ++k)
                    {
                        const auto& p = pieces[k];
                        Event e;
                        e.start = p.start;
                        e.duration = p.duration;
                        e.value = p.value;
                        e.dots = p.dots;
                        e.tupletActual = p.tupletActual;
                        e.tupletNormal = p.tupletNormal;
                        e.tupletGroup = p.beat;
                        for (int index : c->notes)
                        {
                            Head h;
                            h.pitch = notes[size_t(index)].spelled;
                            h.sourceId = notes[size_t(index)].id;
                            h.tiedFromPrevious = k > 0 || c->start < bar.start || (k == 0 && notes[size_t(index)].tieIn);
                            h.tieToNext = k + 1 < pieces.size() || c->end > barEnd || notes[size_t(index)].tieOut;
                            e.heads.push_back(h);
                        }
                        voice.events.push_back(e);
                    }
                    cursor = z;
                }
                addRest(cursor, bar.length);

                // Beams: notes shorter than a quarter, within one beat.
                int group = 0;
                for (size_t k = 0; k < voice.events.size();)
                {
                    auto beamable = [&](const Event& e) {
                        return ! e.rest && e.value >= 8 && e.start / bar.beatLength == (e.start + e.duration - 1) / bar.beatLength;
                    };
                    if (! beamable(voice.events[k]))
                    {
                        ++k;
                        continue;
                    }
                    size_t j = k + 1;
                    const int beatIndex = voice.events[k].start / bar.beatLength;
                    while (j < voice.events.size() && beamable(voice.events[j])
                           && voice.events[j].start / bar.beatLength == beatIndex)
                        ++j;
                    if (j - k >= 2)
                    {
                        for (size_t m = k; m < j; ++m)
                            voice.events[m].beamGroup = group;
                        ++group;
                    }
                    k = j;
                }
                out.bars[b].voices.push_back(std::move(voice));
            }

            // A bar where the upper voice only rests is written as one voice.
            {
                auto& vs = out.bars[b].voices;
                if (vs.size() == 2 && std::all_of(vs[0].events.begin(), vs[0].events.end(), [](const Event& e) { return e.rest; }))
                {
                    vs.erase(vs.begin());
                    vs[0].index = 0;
                }
            }

            // Accidentals: the key signature, then what this bar has already altered on that line.
            std::map<int, int> current;
            std::vector<std::pair<int, std::pair<size_t, size_t>>> order;
            auto& voices = out.bars[b].voices;
            for (size_t v = 0; v < voices.size(); ++v)
                for (size_t k = 0; k < voices[v].events.size(); ++k)
                    order.push_back({ voices[v].events[k].start, { v, k } });
            std::stable_sort(order.begin(), order.end(), [](auto& x, auto& y) { return x.first < y.first; });
            for (auto& [start, at] : order)
                for (auto& h : voices[at.first].events[at.second].heads)
                {
                    const int line = h.pitch.diatonic();
                    const int was = current.count(line) ? current[line] : keyAlter(bar.key.fifths, h.pitch.step);
                    if (! h.tiedFromPrevious && h.pitch.alter != was && out.clef != Clef::rhythm)
                        h.showAccidental = true;
                    current[line] = h.pitch.alter;
                }

            for (size_t v = 0; v < voices.size(); ++v)
                for (size_t k = 0; k < voices[v].events.size(); ++k)
                    for (size_t h = 0; h < voices[v].events[k].heads.size(); ++h)
                    {
                        const auto& head = voices[v].events[k].heads[h];
                        if (! head.tiedFromPrevious && ! written.count(head.sourceId))
                            written[head.sourceId] = { int(staff), int(b), int(v), int(k), int(h) };
                    }
        }
        markOttavas(out);
    }
    for (const auto& n : kept)
        if (written.count(n.id))
            score.written.push_back({ n.id, written[n.id] });
    return score;
}

std::map<int, std::pair<int, int>> writtenSpans(const Score& score)
{
    std::map<int, std::pair<int, int>> spans;
    for (const auto& staff : score.staves)
        for (size_t b = 0; b < staff.bars.size() && b < score.bars.size(); ++b)
            for (const auto& voice : staff.bars[b].voices)
                for (const auto& event : voice.events)
                    for (const auto& head : event.heads)
                    {
                        const int start = score.bars[b].start + event.start;
                        auto [at, added] = spans.try_emplace(head.sourceId, start, start + event.duration);
                        if (!added)
                            at->second = { std::min(at->second.first, start), std::max(at->second.second, start + event.duration) };
                    }
    return spans;
}
}
