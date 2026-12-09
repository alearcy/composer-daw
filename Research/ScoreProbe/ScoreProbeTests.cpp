// E06 automated acceptance (Specs/E06-Display-Quantisation-Probe.md, criteria 1–6).

#include "ScoreFixtures.h"
#include "ScoreLayout.h"

#include <chrono>
#include <cstdio>
#include <algorithm>
#include <functional>
#include <set>
#include <sstream>

using namespace score;

namespace
{
int failures = 0;

void check(bool condition, const std::string& what)
{
    if (! condition)
    {
        ++failures;
        std::printf("FAIL: %s\n", what.c_str());
    }
}

const std::vector<double> sliderPositions { 0.0, 0.25, 0.5, 0.75, 1.0 };

// ----- Inputs ------------------------------------------------------------------------------------------------------

struct Case
{
    std::string name;
    Input input;
    Settings settings;
};

Input notes(std::vector<std::tuple<double, double, int>> list, std::vector<MeterChange> meters = {}, int fifths = 0)
{
    Input in;
    int id = 0;
    for (auto [start, length, pitch] : list)
        in.notes.push_back({ id++, start, length, pitch, 80 });
    in.meters = std::move(meters);
    in.key = KeySignature { fifths, false };
    return in;
}

std::vector<Case> strictCases()
{
    std::vector<Case> cases;
    cases.push_back({ "4/4 rhythms, rests and a tie over the bar line",
                      notes({ { 0, 1, 72 }, { 1, 0.5, 74 }, { 1.5, 0.5, 76 }, { 2, 1.5, 77 }, { 3.5, 0.5, 79 },
                              { 4, 0.25, 81 }, { 4.25, 0.25, 79 }, { 4.5, 0.25, 77 }, { 4.75, 0.25, 76 }, { 5, 0.75, 74 },
                              { 5.75, 0.25, 72 }, { 7, 2, 71 }, { 9, 0.5, 72 }, { 10, 2, 76 } }),
                      {} });
    cases.push_back({ "Triplets and a chord",
                      notes({ { 0, 1, 72 }, { 1, 1.0 / 3, 74 }, { 1 + 1.0 / 3, 1.0 / 3, 76 }, { 1 + 2.0 / 3, 1.0 / 3, 77 },
                              { 2, 2, 79 }, { 2, 2, 72 }, { 2, 2, 76 }, { 4, 2.0 / 3, 74 }, { 4 + 2.0 / 3, 1.0 / 3, 72 } }),
                      {} });
    cases.push_back({ "3/4 with a half note on beat 2 and a dotted half",
                      notes({ { 0, 1, 67 }, { 1, 2, 69 }, { 3, 3, 71 }, { 6, 0.5, 72 }, { 6.5, 0.5, 74 }, { 7, 2, 76 } },
                            { { 0, 3, 4 } }, 1),
                      {} });
    cases.push_back({ "6/8 eighths, dotted quarters and sixteenths",
                      notes({ { 0, 1.5, 72 }, { 1.5, 0.5, 74 }, { 2, 0.5, 76 }, { 2.5, 0.5, 77 }, { 3, 1, 79 }, { 4, 0.5, 77 },
                              { 4.5, 0.25, 76 }, { 4.75, 0.25, 74 }, { 5, 1, 72 } },
                            { { 0, 6, 8 } }),
                      {} });
    cases.push_back({ "Two voices: a held note under a moving line",
                      notes({ { 0, 2, 64 }, { 0, 0.5, 72 }, { 0.5, 0.5, 74 }, { 1, 0.5, 76 }, { 1.5, 0.5, 77 }, { 2, 2, 79 },
                              { 2, 2, 65 } }),
                      {} });
    cases.push_back({ "Meter changes 4/4, 3/4, 2/2",
                      notes({ { 0, 4, 60 }, { 4, 3, 62 }, { 7, 2, 64 }, { 9, 2, 65 } },
                            { { 0, 4, 4 }, { 1, 3, 4 }, { 2, 2, 2 } }),
                      {} });
    cases.push_back({ "Chromatic spelling in F major", notes({ { 0, 1, 65 }, { 1, 1, 66 }, { 2, 1, 67 }, { 3, 1, 68 }, { 4, 4, 69 } }, {}, -1), {} });
    {
        const double t = 2.0 / 3, h = 4.0 / 3;
        cases.push_back({ "Quarter-note triplets over a half note, half-note triplets over a bar",
                          notes({ { 0, t, 72 }, { t, t, 74 }, { 2 * t, t, 76 }, { 2, 2, 77 }, { 4, h, 79 }, { 4 + h, h, 77 },
                                  { 4 + 2 * h, h, 76 } }),
                          {} });
    }
    {
        std::vector<std::tuple<double, double, int>> list;
        for (int k = 0; k < 5; ++k)
            list.push_back({ k / 5.0, 1 / 5.0, 72 + k });
        for (int k = 0; k < 7; ++k)
            list.push_back({ 1 + k / 7.0, 1 / 7.0, 79 - k });
        list.push_back({ 2, 2, 72 });
        cases.push_back({ "Quintuplet and septuplet sixteenths", notes(list), {} });
    }
    {
        std::vector<std::tuple<double, double, int>> list;
        for (int k = 0; k < 8; ++k)
            list.push_back({ k / 16.0, 1 / 16.0, 72 + k });
        list.push_back({ 0.5, 0.5, 79 });
        list.push_back({ 1, 3, 72 });
        Settings fine;
        fine.smallestValue = 64;
        cases.push_back({ "Sixty-fourth notes", notes(list), fine });
    }
    for (unsigned seed : { 1u, 2u, 3u, 4u })
        cases.push_back({ "Generated piano sketch, quantised, seed " + std::to_string(seed), generatedSketch(seed, 12, 0.0), {} });
    return cases;
}

std::vector<Input> playedInputs()
{
    std::vector<Input> inputs;
    for (unsigned seed : { 1u, 2u, 3u, 4u, 5u, 6u })
        inputs.push_back(generatedSketch(seed, 16, 0.06));
    return inputs;
}

// ----- Walking the written score -----------------------------------------------------------------------------------

struct Position
{
    int staff, bar, voice, event;
};

// The next event of the same voice, into the next bar when the bar ends.
bool next(const Score& s, Position& p)
{
    const auto& voices = s.staves[size_t(p.staff)].bars[size_t(p.bar)].voices;
    const int index = voices[size_t(p.voice)].index;
    if (p.event + 1 < int(voices[size_t(p.voice)].events.size()))
    {
        ++p.event;
        return true;
    }
    if (p.bar + 1 >= int(s.bars.size()))
        return false;
    const auto& following = s.staves[size_t(p.staff)].bars[size_t(p.bar + 1)].voices;
    for (size_t v = 0; v < following.size(); ++v)
        if (following[v].index == index && ! following[v].events.empty())
        {
            p = { p.staff, p.bar + 1, int(v), 0 };
            return true;
        }
    return false;
}

const Event& eventAt(const Score& s, const Position& p)
{
    return s.staves[size_t(p.staff)].bars[size_t(p.bar)].voices[size_t(p.voice)].events[size_t(p.event)];
}

// Sounding start, length (ties followed) and pitch of a source note as written.
bool writtenNote(const Score& s, int sourceId, int& start, int& length, int& pitch)
{
    for (const auto& [id, ref] : s.written)
    {
        if (id != sourceId)
            continue;
        Position p { ref.staff, ref.bar, ref.voice, ref.event };
        const Event* e = &eventAt(s, p);
        start = s.bars[size_t(p.bar)].start + e->start;
        pitch = e->heads[size_t(ref.head)].pitch.midi;
        length = e->duration;
        for (int guard = 0; guard < 1000; ++guard)
        {
            auto head = std::find_if(e->heads.begin(), e->heads.end(), [&](const Head& h) { return h.sourceId == sourceId; });
            if (head == e->heads.end() || ! head->tieToNext)
                return true;
            if (! next(s, p))
                return false;
            e = &eventAt(s, p);
            length += e->duration;
        }
        return false;
    }
    return false;
}

std::string serialise(const Score& s)
{
    std::ostringstream o;
    o << s.key.fifths << s.key.minor << '|';
    for (const auto& b : s.bars)
        o << b.start << ',' << b.length << ',' << b.numerator << '/' << b.denominator << ';';
    for (const auto& st : s.staves)
    {
        o << "S" << int(st.clef);
        for (const auto& bar : st.bars)
            for (const auto& v : bar.voices)
            {
                o << "V" << v.index;
                for (const auto& e : v.events)
                {
                    o << '[' << e.start << ',' << e.duration << ',' << e.value << ',' << e.dots << ',' << e.tupletActual
                      << ',' << e.beamGroup << ',' << e.rest;
                    for (const auto& h : e.heads)
                        o << ' ' << h.sourceId << ':' << h.pitch.step << h.pitch.alter << h.pitch.octave << h.tieToNext
                          << h.showAccidental;
                    o << ']';
                }
            }
    }
    return o.str();
}

// ----- Criteria ----------------------------------------------------------------------------------------------------

void roundTrip()
{
    for (const auto& c : strictCases())
        for (double f : sliderPositions)
        {
            Settings settings = c.settings;
            settings.faithful = f;
            const Score s = transcribe(c.input, settings);
            const std::string where = c.name + " at " + std::to_string(f);
            check(s.removed.empty(), where + ": no note removed");
            for (const auto& n : c.input.notes)
            {
                int start = 0, length = 0, pitch = 0;
                const bool found = writtenNote(s, n.id, start, length, pitch);
                check(found, where + ": note " + std::to_string(n.id) + " written");
                if (! found)
                    continue;
                check(std::abs(start - n.start * ticksPerQuarter) <= 1, where + ": note " + std::to_string(n.id) + " start");
                check(std::abs(length - n.length * ticksPerQuarter) <= 1,
                      where + ": note " + std::to_string(n.id) + " length " + std::to_string(length) + " vs "
                          + std::to_string(n.length * ticksPerQuarter));
                check(pitch == n.pitch, where + ": note " + std::to_string(n.id) + " pitch");
            }
        }
}

// A sampled legato line: each note sounds a sixteenth into the next one. One voice, each note cut where the next
// starts; the last keeps its length.
void legato()
{
    const Input in = notes({ { 0, 1.25, 57 }, { 1, 1.25, 60 }, { 2, 1.25, 64 }, { 3, 1.25, 62 }, { 4, 2, 60 } });
    for (double f : sliderPositions)
    {
        Settings settings;
        settings.faithful = f;
        const Score s = transcribe(in, settings);
        for (const auto& st : s.staves)
            for (const auto& bar : st.bars)
                check(bar.voices.size() == 1, "legato line in one voice at " + std::to_string(f));
        const std::vector<double> expected { 1, 1, 1, 1, 2 };
        for (const auto& n : in.notes)
        {
            int start = 0, length = 0, pitch = 0;
            check(writtenNote(s, n.id, start, length, pitch) && length == int(expected[size_t(n.id)] * ticksPerQuarter),
                  "legato note " + std::to_string(n.id) + " cut at the next note (" + std::to_string(length) + ")");
        }
    }
}

// Held notes never disappear: a pad changing one note at a time, a chord whose notes end apart, a rolled chord.
void heldNotes()
{
    const std::vector<Input> inputs {
        notes({ { 0, 6, 69 }, { 0, 4, 72 }, { 0, 8, 64 }, { 4, 3, 71 } }),
        notes({ { 0, 2, 60 }, { 0, 4, 64 }, { 0, 6, 67 }, { 0, 8, 72 } }),
        notes({ { 0, 4, 69 }, { 0.5, 3.5, 64 }, { 1, 3, 57 } }),
    };
    for (size_t i = 0; i < inputs.size(); ++i)
        for (double f : sliderPositions)
        {
            Settings settings;
            settings.faithful = f;
            const Score s = transcribe(inputs[i], settings);
            for (const auto& n : inputs[i].notes)
            {
                int start = 0, length = 0, pitch = 0;
                check(writtenNote(s, n.id, start, length, pitch) && start == int(n.start * ticksPerQuarter)
                          && length == int(n.length * ticksPerQuarter),
                      "held case " + std::to_string(i) + " note " + std::to_string(n.id) + " written whole ("
                          + std::to_string(length) + ")");
            }
        }
}

// High notes go under an 8va line, written an octave lower; the line ends where the notes come down.
void ottava()
{
    const Score s = transcribe(notes({ { 0, 1, 96 }, { 1, 1, 98 }, { 2, 1, 100 }, { 3, 1, 72 } }), {});
    const auto& events = s.staves.front().bars.front().voices.front().events;
    check(events.size() == 4 && events[0].ottava == 1 && events[2].ottava == 1 && events[3].ottava == 0,
          "8va over the high notes only");
    const Score r = transcribe(notes({ { 0, 1, 40 }, { 1, 1, 90 } }), [] { Settings x; x.clef = ClefChoice::rhythm; return x; }());
    check(r.staves.front().clef == Clef::rhythm, "rhythmic staff on request");
}

void determinism()
{
    for (const auto& in : playedInputs())
        for (double f : sliderPositions)
        {
            Settings settings;
            settings.faithful = f;
            check(serialise(transcribe(in, settings)) == serialise(transcribe(in, settings)), "same input, same score");
        }
}

void completeBars(const Score& s, const std::string& where)
{
    for (size_t st = 0; st < s.staves.size(); ++st)
        for (size_t b = 0; b < s.bars.size(); ++b)
        {
            const auto& voices = s.staves[st].bars[b].voices;
            check(! voices.empty() && voices.front().index == 0, where + ": voice 0 in every bar");
            for (const auto& v : voices)
            {
                int cursor = 0;
                for (const auto& e : v.events)
                {
                    check(e.start == cursor, where + ": events follow each other in bar " + std::to_string(b + 1));
                    if (! e.wholeBarRest)
                    {
                        const int written = writtenTicks(e.value, e.dots);
                        check(e.tupletActual == 0 ? written == e.duration : written * e.tupletNormal == e.duration * e.tupletActual,
                              where + ": written value matches duration in bar " + std::to_string(b + 1));
                    }
                    check(e.rest == e.heads.empty(), where + ": a rest has no heads, a note has some");
                    cursor = e.start + e.duration;
                }
                check(cursor == s.bars[b].length, where + ": voice " + std::to_string(v.index) + " fills bar "
                                                       + std::to_string(b + 1) + " (" + std::to_string(cursor) + " of "
                                                       + std::to_string(s.bars[b].length) + ")");
            }
        }
}

void bars()
{
    for (const auto& c : strictCases())
        for (double f : sliderPositions)
        {
            Settings settings;
            settings.faithful = f;
            completeBars(transcribe(c.input, settings), c.name);
        }
    for (const auto& in : playedInputs())
        for (double f : sliderPositions)
            for (int smallest : { 8, 16, 32 })
            {
                Settings settings;
                settings.faithful = f;
                settings.smallestValue = smallest;
                completeBars(transcribe(in, settings), "played sketch");
            }
}

void mapping()
{
    for (const auto& in : playedInputs())
        for (double f : sliderPositions)
        {
            Settings settings;
            settings.faithful = f;
            const Score s = transcribe(in, settings);
            std::set<int> ids, written, removed(s.removed.begin(), s.removed.end());
            for (const auto& n : in.notes)
                ids.insert(n.id);
            for (const auto& [id, ref] : s.written)
            {
                check(ref.valid(), "written reference valid");
                written.insert(id);
            }
            for (int id : ids)
                check(written.count(id) + removed.count(id) == 1, "note " + std::to_string(id) + " written once or removed");
            std::map<int, int> firstHeads;
            for (const auto& st : s.staves)
                for (const auto& bar : st.bars)
                    for (const auto& v : bar.voices)
                        for (const auto& e : v.events)
                            for (const auto& h : e.heads)
                            {
                                check(ids.count(h.sourceId) == 1, "a written head maps to a source note");
                                if (! h.tiedFromPrevious)
                                    ++firstHeads[h.sourceId];
                            }
            for (int id : written)
                check(firstHeads[id] == 1, "note " + std::to_string(id) + " starts one written chain");
        }
}

// How finely each beat is divided by the notes that start in it, summed over the score: 0 for a beat whose notes
// all start on it, more for eighths, sixteenths and most for tuplets (the transcriber's own complexity scale).
double onsetGridComplexity(const Score& s)
{
    double total = 0;
    for (size_t b = 0; b < s.bars.size(); ++b)
    {
        const auto& bar = s.bars[b];
        std::vector<std::pair<int, double>> grids = bar.compound
            ? std::vector<std::pair<int, double>> { { 1, 0 }, { 3, 1 }, { 6, 2 }, { 12, 3 }, { 24, 4 }, { 2, 2.5 }, { 4, 3.5 } }
            : std::vector<std::pair<int, double>> { { 1, 0 }, { 2, 1 }, { 4, 2 }, { 3, 2.5 }, { 8, 3 }, { 6, 3.5 },
                                                    { 16, 4 }, { 5, 4 }, { 12, 4.5 }, { 7, 5 } };
        std::sort(grids.begin(), grids.end(), [](auto& x, auto& y) { return x.second < y.second; });
        for (int beat = 0; beat < bar.length / bar.beatLength; ++beat)
        {
            std::set<int> offsets;
            for (const auto& st : s.staves)
                for (const auto& v : st.bars[b].voices)
                    for (const auto& e : v.events)
                        if (! e.rest && ! e.heads.front().tiedFromPrevious && e.start / bar.beatLength == beat)
                            offsets.insert(e.start % bar.beatLength);
            double found = 6.0; // Off every grid.
            for (auto [subdivisions, complexity] : grids)
                if (std::all_of(offsets.begin(), offsets.end(), [&](int r) { return r % (bar.beatLength / subdivisions) == 0; }))
                {
                    found = complexity;
                    break;
                }
            total += found;
        }
    }
    return total;
}

void monotonic()
{
    for (const auto& in : playedInputs())
    {
        double previousGrid = 1e300;
        int previousTuplets = 1 << 30;
        for (int step = 10; step >= 0; --step) // From faithful towards clean.
        {
            Settings settings;
            settings.faithful = step / 10.0;
            const Score s = transcribe(in, settings);
            int tuplets = 0;
            for (const auto& st : s.staves)
                for (const auto& bar : st.bars)
                    for (const auto& v : bar.voices)
                        for (const auto& e : v.events)
                            tuplets += ! e.rest && e.tupletActual != 0 ? 1 : 0;
            const double grid = onsetGridComplexity(s);
            check(grid <= previousGrid + 1e-9, "towards clean, notes never start on a finer subdivision ("
                                                   + std::to_string(grid) + " at " + std::to_string(step) + ")");
            check(tuplets <= previousTuplets, "towards clean, no more tuplet notes (" + std::to_string(tuplets) + " at "
                                                  + std::to_string(step) + ")");
            previousGrid = grid;
            previousTuplets = tuplets;
        }
    }
}

void timing()
{
    const auto metrics = Metrics::load(juce::File(BRAVURA_JSON));
    check(metrics.has_value(), "Bravura metadata loads");
    if (! metrics)
        return;
    std::vector<Fixture> fixtures;
    for (const auto& f : fixtureFiles(juce::File(FIXTURES_DIR)))
        for (auto& part : loadFixtures(f))
            fixtures.push_back(std::move(part));
    if (fixtures.empty())
    {
        std::printf("SKIP: no composer fixtures in %s yet; timing the generated sketch instead\n", FIXTURES_DIR);
        fixtures.push_back({ "generated", generatedSketch(7, 64, 0.06) });
    }
    double slowest = 0;
    juce::String slowestName;
    for (const auto& fixture : fixtures)
        for (double zoom : { 20.0, 40.0, 80.0, 160.0, 320.0 })
        {
            const auto t0 = std::chrono::steady_clock::now();
            const Score s = transcribe(fixture.input, {});
            View view;
            view.pixelsPerQuarter = zoom;
            const Layout layout = layoutScore(s, *metrics, view);
            const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
            if (ms > slowest)
            {
                slowest = ms;
                slowestName = fixture.name + " at " + juce::String(zoom) + " px/quarter, " + juce::String(fixture.input.notes.size())
                              + " notes, " + juce::String(layout.items.size()) + " items";
            }
#if defined(NDEBUG)
            check(ms < 50.0, fixture.name.toStdString() + " transcribed and laid out within 50 ms");
#endif
        }
    std::printf("%zu fixture(s); slowest transcribe + layout: %.2f ms (%s)\n", fixtures.size(), slowest, slowestName.toRawUTF8());
#if ! defined(NDEBUG)
    std::printf("SKIP: the 50 ms limit is checked in Release builds only\n");
#endif
}
} // namespace

int main()
{
    roundTrip();
    legato();
    heldNotes();
    ottava();
    determinism();
    bars();
    mapping();
    monotonic();
    timing();
    std::printf(failures == 0 ? "ScoreProbe: all checks passed\n" : "ScoreProbe: %d check(s) failed\n", failures);
    return failures == 0 ? 0 : 1;
}
