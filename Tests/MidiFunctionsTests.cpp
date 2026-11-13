#include "MidiFunctions.h"
#include "StepQueue.h"
#include <iostream>
#include <stdexcept>

// D102: the pure MIDI functions of the drawer.
using namespace composer;
using namespace composer::midifn;

namespace
{
void require(bool condition, const char* message)
{
    if (!condition) throw std::runtime_error(message);
}
bool near(double a, double b, double tolerance = 1.0e-9) { return std::abs(a - b) <= tolerance; }

const std::vector<meter::Change> fourFour { { 0, 4, 4 } };

void quantizeChecks()
{
    QuantizeSettings s; // 1/16 straight, 100 %
    auto q = quantize(fourFour, s, { { 0.30, 1.0, 60, 90 } }, { 0.0 });
    require(near(q[0].start, 0.25) && near(q[0].length, 1.0), "Full strength moves the start and keeps the length");
    s.strength = 0.5;
    q = quantize(fourFour, s, { { 0.30, 1.0, 60, 90 } }, { 0.0 });
    require(near(q[0].start, 0.275), "Half strength moves half the distance");
    s.strength = 1.0;
    s.value = 8; s.feel = grid::Feel::triplet; // 1/3 beat
    q = quantize(fourFour, s, { { 0.30, 0.5, 60, 90 } }, { 0.0 });
    require(near(q[0].start, 1.0 / 3.0), "Triplet grid");
    s.value = 16; s.feel = grid::Feel::dotted; // 0.375
    q = quantize(fourFour, s, { { 0.40, 0.5, 60, 90 } }, { 0.0 });
    require(near(q[0].start, 0.375), "Dotted grid");
    s.feel = grid::Feel::straight; s.value = 8; s.swing = 1.0; // off-beat 0.5 -> 0.5 + 0.5/3
    q = quantize(fourFour, s, { { 0.62, 0.25, 60, 90 } }, { 0.0 });
    require(near(q[0].start, 0.5 + 0.5 / 3.0), "Full swing lands the off-beat on the triplet position");
    q = quantize(fourFour, s, { { 0.95, 0.25, 60, 90 } }, { 0.0 });
    require(near(q[0].start, 1.0), "Swing leaves on-beats alone");
    s.swing = 0; s.value = 16; s.window = 0.5; // a quarter of the 0.25 step
    q = quantize(fourFour, s, { { 0.10, 0.5, 60, 90 }, { 0.30, 0.5, 62, 90 } }, { 0.0, 0.0 });
    require(near(q[0].start, 0.10) && near(q[1].start, 0.25), "Window leaves notes far from the grid alone");
    s.window = 1.0; s.deadZone = 0.5;
    q = quantize(fourFour, s, { { 0.26, 0.5, 60, 90 }, { 0.32, 0.5, 62, 90 } }, { 0.0, 0.0 });
    require(near(q[0].start, 0.26) && near(q[1].start, 0.25), "Dead zone leaves near notes alone");
    s.deadZone = 0;
    s.length = LengthMode::end;
    q = quantize(fourFour, s, { { 0.27, 0.6, 60, 90 } }, { 0.0 });
    require(near(q[0].start, 0.25) && near(q[0].start + q[0].length, 0.75), "Quantize end");
    q = quantize(fourFour, s, { { 0.27, 0.02, 60, 90 } }, { 0.0 });
    require(near(q[0].start, 0.25) && near(q[0].start + q[0].length, 0.5), "A collapsed end goes to the next line");
    s.length = LengthMode::fixed; s.fixedValue = 8; s.fixedFeel = grid::Feel::dotted;
    q = quantize(fourFour, s, { { 0.27, 0.02, 60, 90 } }, { 0.0 });
    require(near(q[0].length, 0.75), "Fixed length, dotted eighth");
    s.length = LengthMode::keep;
    q = quantize(fourFour, s, { { 3.97, 1.0, 60, 90 } }, { 4.0 });
    require(near(q[0].start, 4.0), "Next bar start is a target");
    q = quantize(fourFour, s, { { 4.02, 1.0, 60, 90 } }, { 4.01 });
    require(near(q[0].start, 4.01), "A start never goes before its part");
    const std::vector<meter::Change> threeFour { { 0, 3, 4 } };
    s.value = 2; // half note in 3/4: lines 0, 2, then the bar start 3
    q = quantize(threeFour, s, { { 2.7, 0.2, 60, 90 } }, { 0.0 });
    require(near(q[0].start, 3.0), "Grid restarts at each bar");
}

void humanizeChecks()
{
    HumanizeSettings s;
    s.timingMs = 100; s.velocityAmount = 10;
    const std::vector<Note> notes { { 1.0, 1.0, 60, 100 }, { 1.0, 1.0, 64, 100 }, { 2.0, 1.0, 67, 126 } };
    const auto tr = randoms(7, notes.size()), vr = randoms(8, notes.size());
    require(tr == randoms(7, notes.size()), "Seeded randoms repeat");
    for (auto v : tr) require(v >= -1.0 && v <= 1.0, "Randoms in [-1, 1]");
    const auto h = humanize(s, notes, { 0, 0, 0 }, { 2, 2, 2 }, tr, vr);
    require(near(h[0].start, 1.0 + tr[0] * 0.2) && near(h[1].start, h[0].start), "Chords stay together, ms at the tempo");
    require(near(h[2].start, 2.0 + tr[2] * 0.2), "A lone note moves on its own");
    for (size_t i = 0; i < h.size(); ++i) require(near(h[i].length, notes[i].length), "Lengths are kept");
    require(h[2].velocity <= 127 && h[2].velocity >= 116, "Velocity offsets clamp to 127");
    s.keepChords = false;
    const auto loose = humanize(s, notes, { 0, 0, 0 }, { 2, 2, 2 }, tr, vr);
    require(near(loose[1].start, 1.0 + tr[1] * 0.2), "Chords may loosen");
    s.timingMs = 0; s.velocityAmount = 0;
    require(humanize(s, notes, { 0, 0, 0 }, { 2, 2, 2 }, tr, vr) == notes, "Zero amounts change nothing");
    s.timingMs = 100;
    const auto floored = humanize(s, { { 0.0, 1.0, 60, 100 } }, { 0.0 }, { 2 }, { -1.0 }, { 0.0 });
    require(near(floored[0].start, 0.0), "Never before the part start");
    struct Point { double beat = 0; int value = 0; };
    const auto points = humanizePoints(std::vector<Point> { { 0.0, 0 }, { 1.0, 64 }, { 3.0, 127 } }, 10, 0.5, 3.0, { -1.0, 0.5, 1.0 });
    require(points[0].value == 0 && points[1].value == 69 && points[2].value == 127, "Points in range, clamped");
}

void transposeChecks()
{
    TransposeSettings s;
    s.semitones = 3; s.octaves = -1;
    auto t = transpose(s, { 60, 64 }, {});
    require(t && (*t)[0] == 51 && (*t)[1] == 55, "Chromatic semitones plus octaves");
    s.semitones = 10; s.octaves = 0;
    require(!transpose(s, { 120 }, {}), "Out of range refuses the whole transposition");
    s.inScale = true; s.semitones = 2;
    const chord::Scale cMajor {}, dDorian { 2, chord::Mode::dorian }, fLydian { 5, chord::Mode::lydian };
    t = transpose(s, { 60, 61 }, { cMajor, cMajor });
    require(t && (*t)[0] == 64 && (*t)[1] == 64, "Degrees in C major; an out-of-scale note first goes to its degree");
    t = transpose(s, { 62, 65 }, { dDorian, fLydian });
    require(t && (*t)[0] == 65 && (*t)[1] == 69, "Each note follows its own scale");
    s.semitones = -1;
    t = transpose(s, { 60 }, { cMajor });
    require(t && (*t)[0] == 59, "Down a degree");
    s.semitones = 0; s.octaves = 1;
    t = transpose(s, { 61 }, { cMajor });
    require(t && (*t)[0] == 72, "Octaves add 12 after the degree move");
}

void operatorChecks()
{
    OperatorSettings s;
    const Note note { 2.0, 1.0, 60, 100 };
    auto r = split(note, s, 4.0);
    require(r.size() == 4, "Four equal repeats");
    for (size_t k = 0; k < r.size(); ++k)
        require(near(r[k].start, 2.0 + 0.25 * k) && near(r[k].length, 0.25) && r[k].pitch == 60 && r[k].velocity == 100, "Equal slots");
    s.count = 6; s.curve = 60;
    r = split(note, s, 4.0);
    require(r.size() == 6, "Six accelerating repeats");
    for (size_t k = 1; k < r.size(); ++k) require(r[k].length < r[k - 1].length, "Accelerating: each slot shorter");
    require(near(r.back().length / r.front().length, std::pow(2.0, -60.0 / 25.0), 1.0e-9), "Last/first is 2^(-curve/25)");
    require(near(r.back().start + r.back().length, 3.0), "Slots fill the note");
    s.curve = -100;
    r = split(note, s, 4.0);
    for (size_t k = 1; k < r.size(); ++k) require(r[k].length > r[k - 1].length, "Decelerating: each slot longer");
    require(near(r.back().length / r.front().length, 16.0, 1.0e-9), "-100 gives 16x");
    s.curve = 0; s.count = 4; s.gate = 0.5; s.velocityStart = 1.0; s.velocityEnd = 0.5;
    r = split(note, s, 4.0);
    require(near(r[1].start, 2.25) && near(r[1].length, 0.125), "Gate shortens each repeat, onsets stay");
    require(r[0].velocity == 100 && r[3].velocity == 50, "Velocity ramp");
    s.velocityEnd = 2.0;
    r = split(note, s, 4.0);
    require(r[3].velocity == 127, "Velocity clamps to 127");
    s = {};
    s.byGrid = true; s.gridValue = 8; s.gridFeel = grid::Feel::triplet;
    r = split(note, s, 4.0);
    require(r.size() == 3 && near(r[1].start, 2.0 + 1.0 / 3.0), "Split by triplet grid");
    r = split({ 0.0, 0.9, 60, 100 }, { true, 4, 4 }, 4.0);
    require(r.size() == 1, "A note shorter than one grid step is not split");
    r = split({ 0.0, tick * 1.5, 60, 100 }, s, 4.0);
    require(r.size() == 1, "A note under two ticks is left alone");
    s = {}; s.count = 64;
    r = split({ 0.0, tick * 10, 60, 100 }, s, 4.0);
    require(r.size() == 10, "Slots under a tick reduce the count");
}

void strumChecks()
{
    StrumSettings s; // up, 30 ms
    const std::vector<Note> chordNotes { { 4.0, 1.0, 67, 90 }, { 4.0, 1.0, 60, 90 }, { 4.0, 1.0, 64, 90 }, { 6.0, 1.0, 72, 90 } };
    auto r = strum(s, chordNotes, { 0, 0, 0, 0 }, { 2, 2, 2, 2 }); // 30 ms at 120 bpm = 0.06 beat
    require(near(r[1].start, 4.0) && near(r[2].start, 4.06) && near(r[0].start, 4.12), "Up-strum: low to high");
    require(near(r[0].start + r[0].length, 5.0) && near(r[2].start + r[2].length, 5.0), "Ends stay");
    require(r[3] == chordNotes[3], "A lone note is left alone");
    s.up = false;
    r = strum(s, chordNotes, { 0, 0, 0, 0 }, { 2, 2, 2, 2 });
    require(near(r[0].start, 4.0) && near(r[2].start, 4.06) && near(r[1].start, 4.12), "Down-strum: high to low");
    r = strum(s, chordNotes, { 0, 1, 1, 0 }, { 2, 2, 2, 2 });
    require(near(r[0].start, 4.0) && near(r[2].start, 4.0) && near(r[1].start, 4.06), "Chords never span parts (down: E then C; G alone)");
    s.ms = 0;
    require(strum(s, chordNotes, { 0, 0, 0, 0 }, { 2, 2, 2, 2 }) == chordNotes, "Zero ms changes nothing");
    s.ms = 200; s.up = true;
    r = strum(s, { { 0, 0.1, 60, 90 }, { 0, 0.1, 64, 90 }, { 0, 0.1, 67, 90 } }, { 0, 0, 0 }, { 2, 2, 2 });
    require(r[2].length >= tick - 1.0e-12 && r[2].start + r[2].length <= 0.1 + 1.0e-9, "A note never shortens below one tick");
}

void legatoChecks()
{
    const std::vector<Note> part { { 0, 0.5, 60, 80 }, { 0, 0.5, 64, 80 }, { 1, 3, 62, 80 }, { 1.5, 0.25, 62, 80 }, { 2, 0.25, 60, 80 }, { 4, 3, 60, 80 } };
    const auto r = legato({ part[0], part[1], part[2], part[4], part[5] }, part, 120.0 / 960.0);
    require(near(r[0].length, 1.125) && near(r[1].length, 1.125), "A chord reaches the next attack plus the overlap");
    require(near(r[2].length, 0.5), "Cut at the next note of the same pitch");
    require(near(r[3].length, 2), "The overlap never crosses the next same pitch");
    require(near(r[4].length, 3), "The last attack keeps its length");
}

void queueChecks()
{
    step::Queue queue;
    bool missed = true;
    require(queue.pop(missed).empty() && !missed, "An empty queue");
    for (int i = 0; i < 10; ++i) require(queue.push({ i % 2 == 0, 60 + i, 100 }), "Push");
    auto events = queue.pop(missed);
    require(events.size() == 10 && !missed && events[3] == step::Event { false, 63, 100 }, "Events come back in order");
    int pushed = 0;
    for (int i = 0; i < step::Queue::capacity + 20; ++i) pushed += queue.push({ true, i % 128, 90 }) ? 1 : 0;
    require(pushed == step::Queue::capacity - 1, "A full queue refuses the newest events");
    events = queue.pop(missed);
    require(missed && events.size() == static_cast<size_t>(pushed) && events.front().pitch == 0, "Overflow is reported once, the oldest kept");
    require(queue.push({ true, 1, 1 }) && queue.pop(missed).size() == 1 && !missed, "After draining it works again, the report cleared");
}
}

int main()
{
    try
    {
        quantizeChecks();
        humanizeChecks();
        transposeChecks();
        operatorChecks();
        queueChecks();
        strumChecks();
        legatoChecks();
    }
    catch (const std::exception& e)
    {
        std::cerr << "FAILED: " << e.what() << "\n";
        return 1;
    }
    std::cout << "MIDI functions: all checks passed\n";
    return 0;
}
