#pragma once

// E06: display quantisation. MIDI notes, meter and key in; written notation out. Plain C++ with no GUI or engine
// dependency, so D86 (score lane) and D117 (MusicXML export) can take it into the app unchanged.

#include <map>
#include <optional>
#include <vector>

namespace score
{
// Written positions are exact integers: 6720 ticks per quarter note (2^6 · 3 · 5 · 7) hold every binary value down
// to the 64th and every tuplet the transcriber can choose, and every position of a 960 PPQ file.
inline constexpr int ticksPerQuarter = 6720;

// Times are in quarter notes from the start of the first bar.
struct SourceNote
{
    int id = 0;
    double start = 0.0, length = 0.0;
    int pitch = 60, velocity = 100;
    bool operator==(const SourceNote&) const = default;
};

// The meter in force from `bar` (0-based) on. A missing or late first entry means 4/4 from bar 0.
struct MeterChange
{
    int bar = 0, numerator = 4, denominator = 4;
    bool operator==(const MeterChange&) const = default;
};

// `fifths` counts sharps (positive) or flats (negative) of the key signature; a minor key uses its relative major's.
struct KeySignature
{
    int fifths = 0;
    bool minor = false;
    bool operator==(const KeySignature&) const = default;
};

// The key in force from `bar` (0-based) on.
struct KeyChange
{
    int bar = 0;
    KeySignature key;
    bool operator==(const KeyChange&) const = default;
};

// A chord symbol in force over [start, end): its root spelled (step 0 = C … 6 = B) and its tones as
// (semitones above the root, degree 1…13), so a chord tone takes the letter of its degree.
struct ChordSymbol
{
    double start = 0.0, end = 0.0;
    int rootStep = 0, rootAlter = 0;
    std::vector<std::pair<int, int>> tones;
    bool operator==(const ChordSymbol&) const = default;
};

enum class ClefChoice { automatic, treble, bass, grand, alto, tenor, rhythm };

struct Settings
{
    double faithful = 0.5;      // 0 = cleanest, 1 = most faithful to the performance.
    int smallestValue = 16;     // The shortest written value: 4, 8, 16, 32 or 64.
    bool tuplets = true;
    bool removeShortNotes = true;
    bool removeOverlaps = true;
    ClefChoice clef = ClefChoice::automatic;
    int handSplit = 0; // Grand staff: 0 automatic, else the lowest MIDI pitch of the upper staff.
    bool operator==(const Settings&) const = default;
};

struct Input
{
    std::vector<SourceNote> notes;
    std::vector<MeterChange> meters;
    std::optional<KeySignature> key; // Inferred from the notes when missing.
    std::vector<ChordSymbol> chords;
    std::vector<KeyChange> keys; // D117: later key changes, sorted; before the first one, `key`.
    double length = 0; // Quarters the bars cover even after the last note.
    bool operator==(const Input&) const = default;
};

enum class Clef { treble, bass, alto, tenor, rhythm }; // rhythm: one line, every note on it.

struct Pitch
{
    int midi = 60, step = 0, alter = 0, octave = 4;
    int diatonic() const { return octave * 7 + step; }
};

// The staff position of a pitch: 0 the bottom line, 8 the top line, 2 a line apart. A rhythmic staff writes every
// note on its line (4); `ottava` octaves are written under an 8va (positive) or 8vb (negative) line.
inline int staffPosition(const Pitch& p, Clef clef, int ottava = 0)
{
    switch (clef)
    {
        case Clef::treble: return p.diatonic() - 30 - 7 * ottava;
        case Clef::bass: return p.diatonic() - 18 - 7 * ottava;
        case Clef::alto: return p.diatonic() - 24 - 7 * ottava;
        case Clef::tenor: return p.diatonic() - 22 - 7 * ottava;
        case Clef::rhythm: break;
    }
    return 4;
}

struct Head
{
    Pitch pitch;
    int sourceId = -1;
    bool tieToNext = false, tiedFromPrevious = false;
    bool showAccidental = false; // Shows pitch.alter (a natural when 0).
};

struct Event
{
    int start = 0, duration = 0; // Sounding ticks, relative to the bar.
    int value = 4, dots = 0;     // Written value as a fraction of a whole note: 1, 2, 4, 8, 16, 32, 64.
    int tupletActual = 0, tupletNormal = 0, tupletGroup = -1; // tupletActual 0: not in a tuplet.
    int beamGroup = -1;
    int ottava = 0; // Octaves written under an ottava line: 1 8va, 2 15ma, -1 8vb.
    bool rest = false, wholeBarRest = false;
    std::vector<Head> heads; // Low to high.
};

struct Voice
{
    int index = 0; // 0 is the upper voice (stems up when two voices share the bar), 1 the lower.
    std::vector<Event> events;
};

struct StaffBar
{
    std::vector<Voice> voices; // Voice 0 always; voice 1 only where it has notes.
};

struct Staff
{
    Clef clef = Clef::treble;
    std::vector<StaffBar> bars;
};

struct Bar
{
    int start = 0, length = 0; // Ticks.
    int numerator = 4, denominator = 4;
    bool meterChange = false;
    int beatLength = 0;
    bool compound = false;
    KeySignature key; // In force in this bar.
};

// Where a source note is written: its first (or only) head; tied continuations carry the same sourceId.
struct WrittenRef
{
    int staff = -1, bar = -1, voice = -1, event = -1, head = -1;
    bool valid() const { return staff >= 0; }
};

struct Score
{
    KeySignature key;
    std::vector<Bar> bars;
    std::vector<Staff> staves; // One, or two for a grand staff (treble first).
    std::vector<std::pair<int, WrittenRef>> written; // sourceId → first head, in source order.
    std::vector<int> removed;                        // sourceIds removed as too short.
};

Score transcribe(const Input&, const Settings&);

// Each written source note's first start and last tied end, in ticks from the first bar.
std::map<int, std::pair<int, int>> writtenSpans(const Score&);
// Ticks of a written value with dots (no tuplet).
int writtenTicks(int value, int dots);
// The Krumhansl–Schmuckler estimate used when the input has no key.
KeySignature inferKey(const std::vector<SourceNote>&);
}
