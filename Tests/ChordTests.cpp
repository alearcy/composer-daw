// D06 — the pure chord model: names, parsing, recognition, scales, numerals and the lane rules (D06.1),
// voicing, voice leading, rhythm and the write conflict (D06.2), and the piano roll's harmony (D06.3):
// chord track from notes, stacked thirds, strum, folded rows and out-of-chord notes.
#include "ChordMap.h"
#include "ChordVoicing.h"
#include "ChordPlayback.h"
#include "ChordNotes.h"
#include <iostream>
#include <stdexcept>

using namespace composer;
using namespace composer::chord;

namespace
{
void require(bool condition, const juce::String& message)
{
    if (!condition) throw std::runtime_error(message.toStdString());
}

std::vector<int> notes(std::initializer_list<int> list) { return list; }

juce::String recognised(std::initializer_list<int> list)
{
    const auto c = recognise(notes(list));
    return c ? name(*c) : juce::String("-");
}

void names()
{
    for (const auto* text : { "C", "Cm", "Cmaj7", "Dm7b5", "G7(b9)/B", "F#dim7", "Bbsus4", "C6/9", "C6/9/E", "Cmaj9",
                              "Am", "E7(b9)", "G7sus4", "Cmaj7/E", "Dm9", "C5", "Caug", "Cm(maj7)", "C7#5(b9)", "Fadd9",
                              "Ebm6", "Bdim", "C13", "C7(#9,b13)", "Csus2", "Gm11" })
    {
        const auto parsed = parse(text);
        require(parsed.has_value(), juce::String("Parses ") + text);
        // C major's mixed spelling (Bb, Eb, F#) covers every root in the list.
        const auto printed = name(*parsed);
        require(printed == text, juce::String("Round trip ") + text + " printed " + printed);
    }
    require(!parse("H7") && !parse("Cxyz") && !parse("C/") && !parse(""), "Nonsense names parse to nothing");
    require(parse("Cmin7") == parse("Cm7") && parse("C-7") == parse("Cm7") && parse("CM7") == parse("Cmaj7"),
            "Common aliases read as the canonical chord");
    require(name(*parse("C/C")) == "C", "A slash naming the root is dropped");
    const auto g = *parse("G7(b9)/B");
    require(g.root == 7 && g.bass == 11 && g.extension == Extension::seventh && g.alterations == flat9, "Fields of G7(b9)/B");
    require(pitchClasses(g) == std::vector<int>({ 11, 7, 2, 5, 8 }), "G7(b9)/B is B, then G D F Ab");
    require(intervals(*parse("C13")) == std::vector<int>({ 0, 4, 7, 10, 14, 21 }), "A thirteenth omits the eleventh");
    require(intervals(*parse("F#dim7")) == std::vector<int>({ 0, 3, 6, 9 }), "dim7 has a diminished seventh");
}

void recognition()
{
    require(recognised({ 60, 64, 67 }) == "C" && recognised({ 64, 67, 72 }) == "C/E" && recognised({ 67, 72, 76 }) == "C/G",
            "A major triad in root position and inversions");
    require(recognised({ 57, 60, 64 }) == "Am" && recognised({ 60, 64, 69 }) == "Am/C", "Minor triad and inversion");
    require(recognised({ 59, 62, 65 }) == "Bdim" && recognised({ 60, 64, 68 }) == "Caug", "Diminished and augmented triads: " + recognised({ 59, 62, 65 }) + " " + recognised({ 60, 64, 68 }));
    require(recognised({ 60, 62, 67 }) == "Csus2" && recognised({ 60, 65, 67 }) == "Csus4" && recognised({ 48, 55 }) == "C5",
            "Suspended and power chords");
    require(recognised({ 60, 64, 67, 71 }) == "Cmaj7" && recognised({ 64, 67, 71, 72 }) == "Cmaj7/E", "Major seventh");
    require(recognised({ 55, 59, 62, 65 }) == "G7" && recognised({ 59, 62, 65, 67 }) == "G7/B", "Dominant seventh");
    require(recognised({ 62, 65, 68, 72 }) == "Dm7b5", "Half-diminished beats Fm6/D");
    require(recognised({ 65, 68, 72, 74 }) == "Fm6", "Fm6 in root position");
    require(recognised({ 60, 64, 67, 69 }) == "C6" && recognised({ 57, 60, 64, 67 }) == "Am7", "C6 or Am7 by the bass");
    require(recognised({ 62, 65, 69, 72, 76 }) == "Dm9" && recognised({ 66, 69, 72, 75 }) == "F#dim7", "Ninth and dim7");
    require(recognised({ 59, 67, 65, 62, 68 }) == "G7(b9)/B", "An altered dominant over its third");
    require(recognised({ 60 }) == "-" && recognised({ 60, 72 }) == "-" && recognised({}) == "-",
            "Fewer than two pitch classes names nothing");
    require(recognised({ 60, 61, 62 }) == "-", "A cluster no chord matches names nothing");
}

void scales()
{
    const Scale c {}, a { 9, Mode::harmonicMinor }, f { 5, Mode::major }, e { 4, Mode::major };
    require(inScale(c, 0) && !inScale(c, 1) && inScale(a, 8) && !inScale(a, 7), "Scale membership, harmonic minor's G#");
    require(noteName(10, c) == "Bb" && noteName(6, c) == "F#" && noteName(10, e) == "A#" && noteName(10, f) == "Bb",
            "Spelling follows the key signature");
    require(scaleName(a) == "A harmonic minor" && scaleName({ 6, Mode::major }) == "F# major" && scaleName({ 10, Mode::naturalMinor }) == "Bb natural minor",
            "Scale names");
    juce::StringArray triads, sevenths, numerals, seventhNumerals;
    for (const auto& chordOf : diatonic(c, false)) { triads.add(name(chordOf, c)); numerals.add(numeral(chordOf, c)); }
    for (const auto& chordOf : diatonic(c, true)) { sevenths.add(name(chordOf, c)); seventhNumerals.add(numeral(chordOf, c)); }
    require(triads.joinIntoString(" ") == "C Dm Em F G Am Bdim", "Diatonic triads of C major: " + triads.joinIntoString(" "));
    require(numerals.joinIntoString(" ") == juce::String::fromUTF8("I ii iii IV V vi vii°"), "Numerals of C major: " + numerals.joinIntoString(" "));
    require(sevenths.joinIntoString(" ") == "Cmaj7 Dm7 Em7 Fmaj7 G7 Am7 Bm7b5", "Diatonic sevenths of C major: " + sevenths.joinIntoString(" "));
    require(seventhNumerals.joinIntoString(" ") == juce::String::fromUTF8("Imaj7 ii7 iii7 IVmaj7 V7 vi7 viiø7"), "Seventh numerals: " + seventhNumerals.joinIntoString(" "));
    juce::StringArray harmonic;
    for (const auto& chordOf : diatonic(a, true)) harmonic.add(name(chordOf, a));
    require(harmonic.joinIntoString(" ") == "Am(maj7) Bm7b5 Caug(maj7) Dm7 E7 Fmaj7 G#dim7", "Harmonic minor sevenths: " + harmonic.joinIntoString(" "));
    for (int m = 0; m < modeCount; ++m)
    {
        const Scale scale { 2, static_cast<Mode>(m) };
        const auto triadsOf = diatonic(scale, false), seventhsOf = diatonic(scale, true);
        require(triadsOf.size() == 7 && seventhsOf.size() == 7, "Seven diatonic chords in " + scaleName(scale));
        for (const auto& chordOf : seventhsOf)
            require(numeral(chordOf, scale).isNotEmpty(), "Every diatonic chord has a numeral in " + scaleName(scale));
    }
    require(numeral(*parse("Dm9"), c) == "ii9" && numeral(*parse("G7sus4"), c) == "V7sus4"
                && numeral(*parse("Cmaj7/E"), c) == "Imaj7/E" && numeral(*parse("E7(b9)"), a) == "V7(b9)"
                && numeral(*parse("Am"), { 9, Mode::naturalMinor }) == "i",
            "Numerals from the mockup");
    require(numeral(*parse("Eb"), c).isEmpty() && numeral(*parse("C/F#"), c).isEmpty(), "A non-diatonic chord has no numeral");
}

void timelines()
{
    const Chord cMajor {}, gMajor { 7 };
    const std::vector<Event> lane { { 1, 0, 4, cMajor }, { 2, 4, 8, gMajor }, { 3, 8, 12, cMajor } };
    require(at(lane, 4)->id == 2 && at(lane, 3.99)->id == 1 && !at(lane, 12), "The chord at a beat; ends are exclusive");
    auto placed = place(lane, { { 2, 2, 6, gMajor } });
    require(placed.size() == 3 && placed[0].end == 2 && placed[1].start == 2 && placed[2].start == 8,
            "A moved chord trims the earlier one it lands on");
    placed = place(lane, { { 1, 6, 10, cMajor } });
    require(placed.size() == 3 && placed[0].id == 2 && placed[0].end == 6 && placed[2].start == 10,
            "Both neighbours are trimmed around a placed chord");
    placed = place(lane, { { 4, 3, 13, cMajor } });
    require(placed.size() == 2 && placed[0].id == 1 && placed[0].end == 3, "Covered chords are removed");
    placed = place({ { 1, 0, 16, cMajor } }, { { 2, 4, 8, gMajor } });
    require(placed.size() == 2 && placed[0].end == 4, "A chord spanning a placed one ends where it starts");
    const std::vector<ScaleEvent> keys { { 2, 32, { 9, Mode::harmonicMinor } }, { 1, 0, {} } };
    require(scaleAt(keys, 0) == Scale {} && scaleAt(keys, 31.9) == Scale {} && scaleAt(keys, 32).key == 9
                && scaleAt({}, 10) == Scale {},
            "The scale in force; C major without changes");
    Recorder recorder;
    recorder.hear(0, cMajor);
    recorder.hear(1, cMajor);
    recorder.hear(4, gMajor);
    recorder.hear(6, std::nullopt);
    recorder.hear(8, cMajor);
    const auto heard = recorder.finish(10);
    require(heard.size() == 3 && heard[0].end == 4 && heard[1].start == 4 && heard[1].end == 6 && heard[2].start == 8
                && heard[2].end == 10,
            "Recording starts an event at each change and ends it at the next change or silence");
    require(firstFreeId({ 1, 2, 4 }) == 3 && firstFreeId({}) == 1, "First free id");
}
using Pitches = std::vector<int>;

juce::String spelled(const Pitches& pitches)
{
    juce::StringArray names;
    for (const auto p : pitches) names.add(pitchName(p));
    return names.joinIntoString(" ");
}

void voicing()
{
    WriteSettings s;
    const auto cmaj7 = *parse("Cmaj7"), c = *parse("C");
    require(pitchName(60) == "C4" && pitchName(71) == "B4" && pitchName(36) == "C2", "Pitch names, C4 = 60");
    s.topNote = 71;
    require(upperVoices(cmaj7, 0, s) == Pitches({ 60, 64, 67, 71 }), "Close Cmaj7 under B4: " + spelled(upperVoices(cmaj7, 0, s)));
    s.spread = Spread::drop2;
    require(upperVoices(cmaj7, 0, s) == Pitches({ 55, 60, 64, 71 }), "Drop-2 of Cmaj7 from top B4 is G3 C4 E4 B4: " + spelled(upperVoices(cmaj7, 0, s)));
    s.spread = Spread::drop3;
    require(upperVoices(cmaj7, 0, s) == Pitches({ 52, 60, 67, 71 }), "Drop-3 of Cmaj7: " + spelled(upperVoices(cmaj7, 0, s)));
    s.spread = Spread::drop24;
    require(upperVoices(cmaj7, 0, s) == Pitches({ 48, 55, 64, 71 }), "Drop-2+4 of Cmaj7: " + spelled(upperVoices(cmaj7, 0, s)));
    s.spread = Spread::open;
    require(upperVoices(c, 0, s) == Pitches({ 52, 60, 67 }), "Open C: " + spelled(upperVoices(c, 0, s)));
    require(upperVoices(*parse("C5"), 0, s) == Pitches({ 60, 67 }), "A power chord has nothing to drop");
    s = {};
    require(upperVoices(c, 0, s) == Pitches({ 60, 64, 67 }) && upperVoices(c, 1, s) == Pitches({ 64, 67, 72 })
                && upperVoices(c, 2, s) == Pitches({ 55, 60, 64 }) && upperVoices(c, 3, s) == upperVoices(c, 2, s),
            "Inversions of C under C5; a triad has no third inversion");
    require(upperVoices(c, 0, s, 1) == Pitches({ 48, 52, 55 }), "An octave below the top note");
    require(upperVoices(*parse("Dm9"), 1, s) == Pitches({ 53, 57, 60, 62, 64 }), "Dm9 first inversion: " + spelled(upperVoices(*parse("Dm9"), 1, s)));

    // Voice leading: C F G C in close position, no voice moving more than a tone.
    std::vector<Event> progression { { 1, 0, 4, c }, { 2, 4, 8, *parse("F") }, { 3, 12, 16, *parse("G") }, { 4, 16, 20, c } };
    auto voiced = voiceProgression(progression, s);
    require(voiced.size() == 4 && voiced[0].upper == Pitches({ 60, 64, 67 }) && voiced[1].upper == Pitches({ 60, 65, 69 })
                && voiced[2].upper == Pitches({ 62, 67, 71 }) && voiced[3].upper == Pitches({ 64, 67, 72 }),
            "C F G C leads to " + spelled(voiced[1].upper) + " | " + spelled(voiced[2].upper) + " | " + spelled(voiced[3].upper));
    for (size_t i = 1; i < voiced.size(); ++i)
        require(movement(voiced[i - 1].upper, voiced[i].upper).widest <= 2, "No voice moves more than two semitones");
    require(totalMovement(voiced) == 3 + 6 + 3, "Total movement of C F G C");
    // A locked chord keeps the explicit inversion and the next chord leads from it.
    progression[1].lockInversion = true;
    voiced = voiceProgression(progression, s);
    require(voiced[1].upper == Pitches({ 65, 69, 72 }) && voiced[2].upper == Pitches({ 62, 67, 71 }),
            "A locked F stays in root position and G leads from it: " + spelled(voiced[2].upper));
    progression[1].lockInversion = false;
    s.voiceLeading = false;
    voiced = voiceProgression(progression, s);
    require(voiced[1].upper == Pitches({ 65, 69, 72 }) && voiced[2].upper == Pitches({ 55, 59, 62 }), "Without voice leading every chord is explicit");
    require(movement({ 60, 64, 67 }, { 60, 64, 67, 71 }).total == 4, "Unequal voicings: each note to its nearest neighbour");

    // Bass and doubling.
    s = {};
    require(withBass({ 60, 64, 67 }, c, s) == Pitches({ 60, 64, 67 }), "No bass by default");
    require(withBass({ 60, 64, 67 }, *parse("C/E"), s) == Pitches({ 52, 60, 64, 67 }), "A slash bass always sits under the voices");
    s.separateBass = true;
    require(withBass({ 60, 64, 67 }, c, s) == Pitches({ 36, 60, 64, 67 }) && withBass({ 60, 64, 67 }, *parse("C/G"), s) == Pitches({ 43, 60, 64, 67 }),
            "Separate bass in octave 2");
    s.bassOctave = 4;
    require(withBass({ 60, 64, 67 }, c, s) == Pitches({ 48, 60, 64, 67 }), "A bass octave inside the voices drops under them");
    s = {};
    s.doubleRoot = true;
    require(withBass({ 60, 64, 67 }, c, s) == Pitches({ 48, 60, 64, 67 }) && withBass({ 64, 67, 72 }, c, s) == Pitches({ 60, 64, 67, 72 }),
            "The doubled root sits under the lowest voice");
    require(withBass({ 130, 140 }, c, {}) == Pitches({ 116, 118 }), "Pitches above 127 move down by octaves");
    require(detail::inRange(-3) == 9 && detail::inRange(128) == 116 && detail::inRange(64) == 64, "Range clamping by octaves");
    WriteSettings wild;
    wild.inversion = 9; wild.topNote = 400; wild.gate = 0; wild.velocity = 300; wild.bassOctave = -5;
    wild = clamped(wild);
    require(wild.inversion == 3 && wild.topNote == 108 && wild.gate == 1 && wild.velocity == 127 && wild.bassOctave == 0, "Settings are clamped");
}

void rhythm()
{
    WriteSettings s;
    const std::vector<Event> one { { 1, 2, 6, *parse("C") } };
    auto notes = render(one, s);
    require(notes.size() == 3 && notes[0] == VoicedNote { 60, 2, 4, 72 }, "Sustain: one note per voice, the event's length");
    s.rhythm = RhythmValue::quarter;
    s.gate = 50;
    s.velocity = 100;
    notes = render(one, s);
    require(notes.size() == 12 && notes[0] == VoicedNote { 60, 2, 0.5, 100 } && notes[9] == VoicedNote { 60, 5, 0.5, 100 },
            "Quarter notes at half gate");
    require(std::abs(stepBeats(RhythmValue::eighth, Feel::triplet) - 1.0 / 3.0) < 1.0e-9
                && stepBeats(RhythmValue::quarter, Feel::dotted) == 1.5 && stepBeats(RhythmValue::whole, Feel::straight) == 4
                && stepBeats(RhythmValue::sixteenth, Feel::straight) == 0.25 && stepBeats(RhythmValue::sustain, Feel::dotted) == 0,
            "Step lengths");
    s.rhythm = RhythmValue::eighth;
    s.feel = Feel::triplet;
    require(render(one, s).size() == 36, "Eighth triplets: twelve steps over four beats");
    s.rhythm = RhythmValue::whole;
    s.feel = Feel::dotted;
    s.gate = 100;
    notes = render({ { 1, 0, 8, *parse("C") } }, s);
    require(notes.size() == 6 && notes[3].start == 6 && notes[3].length == 2, "The last step ends with the event");

    const std::vector<VoicedNote> existing { { 60, 0, 1, 80 }, { 62, 4, 1, 80 }, { 64, 7.5, 2, 80 }, { 65, 8, 1, 80 } }, added { { 72, 4, 4, 72 } };
    require(written(existing, added, 4, 8, Conflict::add).size() == 5, "Add keeps every note");
    const auto replaced = written(existing, added, 4, 8, Conflict::replace);
    require(replaced.size() == 3 && replaced[0].pitch == 60 && replaced[1].pitch == 65 && replaced[2].pitch == 72,
            "Replace removes the notes that start in the range");
    require(span({ { 1, 4, 8, {} }, { 2, 12, 16, {} } }) == std::pair<double, double>(4, 16), "The span of a selection");
}
// Play via: what the playback node sends for a block, from the published snapshot.
void playback()
{
    using namespace composer::chordPlayback;
    struct Sent { int pitch, velocity; double fraction; bool operator==(const Sent&) const = default; };
    std::vector<Sent> sent;
    const auto emit = [&sent](int pitch, int velocity, double fraction) { sent.push_back({ pitch, velocity, fraction }); };
    const auto run = [&](const Snapshot* snapshot, Held& held, bool playing, bool locate, double from, double to)
    {
        sent.clear();
        block(snapshot, held, playing, locate, from, to, emit);
        return sent;
    };
    // Two repeated notes of one pitch and a longer one above them.
    const auto snapshot = build({ { 60, 0, 1, 80 }, { 60, 1, 1, 90 }, { 64, 0.5, 3, 70 }, { 200, 0, 1, 80 }, { 62, 0, 0, 80 } });
    require(snapshot->notes.size() == 3 && snapshot->events.size() == 6, "Notes outside 0-127 or without length are left out");
    require(snapshot->events[2].beat == 1 && snapshot->events[2].velocity == 0 && snapshot->events[3].beat == 1 && snapshot->events[3].velocity == 90,
            "At one beat the note off comes before the note on");
    Held held;
    require(run(snapshot.get(), held, true, true, 0, 0.75) == std::vector<Sent>({ { 60, 80, 0 }, { 64, 70, 0.5 / 0.75 } }),
            "A block sends the notes that start in it, at their place");
    require(run(snapshot.get(), held, true, false, 0.75, 1.5) == std::vector<Sent>({ { 60, 0, 0.25 / 0.75 }, { 60, 90, 0.25 / 0.75 } }),
            "A repeated pitch is released and started again at the same instant");
    require(run(snapshot.get(), held, true, false, 1.5, 2.0).empty()
                && run(snapshot.get(), held, true, false, 2.0, 2.5) == std::vector<Sent>({ { 60, 0, 0 } }),
            "An end on a block boundary belongs to the next block");
    require(held.holds(64) && !held.holds(60), "The node knows what it holds");
    require(run(snapshot.get(), held, false, false, 2.5, 3.0) == std::vector<Sent>({ { 64, 0, 0 } }) && !held.any(),
            "A stopped transport releases what is held");
    require(run(snapshot.get(), held, true, true, 2.0, 2.5) == std::vector<Sent>({ { 64, 70, 0 } }),
            "A locate starts the notes already sounding there");
    require(run(snapshot.get(), held, true, true, 0.75, 1.0) == std::vector<Sent>({ { 64, 0, 0 }, { 60, 80, 0 }, { 64, 70, 0 } }),
            "A jump releases, then starts what sounds at the new place");
    require(run(nullptr, held, true, false, 1.0, 1.5).size() == 2 && !held.any(), "Play via None releases what is held");
    require(run(nullptr, held, true, false, 1.5, 2.0).empty() && run(snapshot.get(), held, true, false, 5, 6).empty(), "Nothing to send otherwise");
    const auto other = build({ { 60, 0, 1, 80 } });
    require(other->serial != snapshot->serial, "A republished snapshot has a new serial");

    // The handoff: publish, read under the hazard pointer, retire.
    auto& registry = Registry::instance();
    const auto slot = registry.slotFor(424242);
    require(acquire(*slot) == nullptr, "An empty slot reads as nothing");
    release(*slot);
    registry.publish(424242, snapshot);
    const auto* reading = acquire(*slot);
    require(reading == snapshot.get(), "The published snapshot is read");
    registry.publish(424242, other);
    registry.sweep();
    require(registry.retiredCount() == 1, "A snapshot still being read is not freed");
    release(*slot);
    registry.sweep();
    require(registry.retiredCount() == 0, "and is freed once released");
    registry.publish(424242, nullptr);
    registry.sweep();
}
}

void pianoRoll()
{
    // Chord track from notes: one chord per change on the grid, a melody note over held harmony
    // extends it, equal neighbours merge, a cell with no chord leaves a gap.
    const std::vector<HeldNote> part {
        { 0, 4, 48 }, { 0, 4, 52 }, { 0, 4, 55 },          // C for bar 1
        { 4, 5, 72 },                                       // a lone C5 over nothing: extends C
        { 5, 8, 53 }, { 5, 8, 57 }, { 5, 8, 60 },          // F
        { 8, 10, 55 }, { 8, 10, 59 }, { 8, 10, 62 }, { 8, 10, 65 }, // G7
        { 10, 12, 61 },                                     // C#: not a tone of G7, no chord: a gap
    };
    std::vector<double> grid;
    for (double b = 0; b <= 12; b += 1) grid.push_back(b);
    const auto found = analyse(part, grid);
    require(found.size() == 3, "C, F, G7 are found: " + juce::String((int) found.size()));
    require(name(found[0].chord) == "C" && found[0].start == 0 && found[0].end == 5, "C runs on under the melody note");
    require(name(found[1].chord) == "F" && found[1].start == 5 && found[1].end == 8, "F from beat 5 to 8");
    require(name(found[2].chord) == "G7" && found[2].start == 8 && found[2].end == 10, "G7 stops where no chord is heard");
    require(analyse({ { 0, 4, 60 } }, grid).empty(), "One pitch class names no chord");
    require(name(analyse({ { 0, 2, 52 }, { 0, 2, 55 }, { 0, 2, 60 } }, { 0, 2 })[0].chord) == "C/E", "The lowest note is the bass");

    // Stacked thirds in C major from C4: E4 G4 B4 D5 F5 A5, then the ladder stops.
    const Scale cMajor {};
    const auto stack = stackTones(60, 10, cMajor, false);
    require(stack == std::vector<int> { 64, 67, 71, 74, 77, 81 }, "Diatonic thirds up to the thirteenth");
    require(name(*recognise({ 60, 64, 67, 71 })) == "Cmaj7" && numeral(*recognise({ 60, 64, 67, 71 }), cMajor) == "Imaj7",
            "Three steps from C build Cmaj7, Imaj7");
    require(stackTones(62, 2, cMajor, false) == std::vector<int> { 65, 69 }, "From D: F and A (Dm)");
    require(stackTones(61, 1, cMajor, false) == std::vector<int> { 64 }, "Above a tone outside the scale: the lowest scale tone a minor third up");
    const Scale aHarmonic { 9, Mode::harmonicMinor };
    require(stackTones(64, 3, aHarmonic, false) == std::vector<int> { 68, 71, 74 }, "E in A harmonic minor: E7 with G#");
    require(stackTones(60, 4, cMajor, true) == std::vector<int> { 61, 62, 63, 64 }, "Chromatic steps by semitone");
    require(stackTones(120, 6, cMajor, false) == std::vector<int> { 124, 127 }, "The stack stops at 127");
    require(stackTones(125, 5, cMajor, true) == std::vector<int> { 126, 127 }, "A chromatic stack stops at 127 too");
    require(stepsReaching(60, 66, cMajor, false) == 1 && stepsReaching(60, 67, cMajor, false) == 2
                && stepsReaching(60, 59, cMajor, false) == 0 && stepsReaching(60, 127, cMajor, false) == 6,
            "The pointer's pitch reaches every tone at or below it");
    require(intervalName(4) == "M3" && intervalName(7) == "P5" && intervalName(11) == "M7" && intervalName(14) == "M9"
                && intervalName(17) == "P11" && intervalName(21) == "M13" && intervalName(6) == "TT" && intervalName(24) == "P15",
            "Interval names");
    require(stepName(1) == "3" && stepName(2) == "Triad" && stepName(3) == "7th" && stepName(6) == "13th", "Ladder captions");

    // Strum: an up-strum staggers low to high, a down-strum high to low; ends stay and no note
    // starts later than one tick before its end.
    const std::vector<StrumNote> chord { { 0, 4, 67 }, { 0, 4, 60 }, { 0, 4, 64 }, { 0, 0.1, 72 } };
    const auto tick = 1.0 / 960.0;
    const auto up = strumStarts(chord, 0, 0.05, true, tick);
    require(up[1] == 0 && std::abs(up[2] - 0.05) < 1e-9 && std::abs(up[0] - 0.10) < 1e-9, "Up-strum: C, E, G");
    require(std::abs(up[3] - (0.1 - tick)) < 1e-9, "The short top note is not pushed past its end");
    const auto down = strumStarts(chord, 0, 0.05, false, tick);
    require(down[3] == 0 && std::abs(down[0] - 0.05) < 1e-9 && std::abs(down[2] - 0.10) < 1e-9 && std::abs(down[1] - 0.15) < 1e-9,
            "Down-strum: C5, G, E, C");
    const auto again = strumStarts({ { 0.2, 4, 60 }, { 0.0, 4, 64 } }, 0.0, 0.1, true, tick);
    require(again[0] == 0.0 && std::abs(again[1] - 0.1) < 1e-9, "Re-strumming starts again from the anchor");

    // Fold: Off shows every row, Scale the scale tones plus the pitches with notes, Used only those.
    require(foldedPitches(Fold::off, {}, {}).size() == 128, "Off: every row");
    const auto scaleRows = foldedPitches(Fold::scale, { cMajor }, { 61 });
    require(scaleRows.front() == 127 && std::find(scaleRows.begin(), scaleRows.end(), 61) != scaleRows.end()
                && std::find(scaleRows.begin(), scaleRows.end(), 63) == scaleRows.end(),
            "Scale keeps the white keys and a note's pitch");
    const auto union_ = foldedPitches(Fold::scale, { cMajor, aHarmonic }, {});
    require(std::find(union_.begin(), union_.end(), 68) != union_.end(), "Every scale in force over the range counts");
    require(foldedPitches(Fold::used, { cMajor }, { 64, 60, 60 }) == std::vector<int> { 64, 60 }, "Used: the pitches with notes, top first");
    require(foldedPitches(Fold::used, { cMajor }, {}).size() == 128, "Used with no note: every row");
}

// D68: one track per voice, top-down by polyphony.
void voiceSplit()
{
    const auto split = [](std::vector<HeldNote> n) { return splitVoices(n); };
    {
        const auto r = split({ { 0, 1, 60 }, { 0, 1, 64 }, { 0, 1, 67 }, { 1, 2, 60 }, { 1, 2, 64 }, { 1, 2, 67 } });
        require(r.voices == 3 && r.voiceOf == std::vector<int>({ 2, 1, 0, 2, 1, 0 }), "Equal triads: top note is voice 1");
    }
    {
        const auto r = split({ { 0, 1, 60 }, { 0, 1, 64 }, { 0, 1, 67 }, { 0, 1, 71 }, { 1, 2, 62 }, { 1, 2, 65 }, { 1, 2, 69 } });
        require(r.voices == 4 && r.voiceOf == std::vector<int>({ 3, 2, 1, 0, 2, 1, 0 }), "Seventh then triad: the lowest voice rests");
    }
    {
        const auto r = split({ { 0, 4, 48 }, { 0, 1, 64 }, { 0, 1, 67 }, { 1, 2, 65 }, { 1, 2, 69 } });
        require(r.voices == 3 && r.voiceOf == std::vector<int>({ 2, 1, 0, 1, 0 }), "A held bass stays in the bottom voice");
    }
    {
        const auto r = split({ { 0, 4, 60 }, { 0, 4, 64 }, { 0, 4, 67 }, { 2, 3, 84 } });
        require(r.voices == 4 && r.voiceOf == std::vector<int>({ 2, 1, 0, 3 }),
                "A top note entering over held voices takes the free voice below");
    }
    {
        const auto r = split({ { 0, 1, 60 }, { 0, 1, 60 } });
        require(r.voices == 2 && r.voiceOf == std::vector<int>({ 0, 1 }), "Unison doubling: the first note given is the upper voice");
    }
    {
        const auto r = split({ { 0, 1, 60 }, { 1, 2, 62 }, { 2, 3, 64 } });
        require(r.voices == 1, "Notes that never overlap make one voice");
        require(split({}).voices == 0, "No notes, no voices");
    }
    {
        // Voices never overlap themselves.
        const std::vector<HeldNote> n { { 0, 3, 72 }, { 0, 1, 60 }, { 0.5, 2, 67 }, { 1, 2.5, 64 }, { 2, 4, 76 }, { 2.5, 3, 55 } };
        const auto r = splitVoices(n);
        for (size_t a = 0; a < n.size(); ++a)
            for (size_t b = a + 1; b < n.size(); ++b)
                require(r.voiceOf[a] != r.voiceOf[b] || n[a].end <= n[b].start + epsilon || n[b].end <= n[a].start + epsilon,
                        "Two notes of one voice overlap");
    }
}

// D69: the nearest scale pitch, ties downward, inside 0-127.
void scaleQuantise()
{
    const Scale cMajor {}, dMajor { 2, Mode::major }, aHarmonic { 9, Mode::harmonicMinor };
    for (int p = 0; p < 128; ++p)
    {
        const auto q = toScale(cMajor, p);
        require(inScale(cMajor, q) && std::abs(q - p) <= 1 && q >= 0 && q <= 127, "Every pitch lands on the scale within a semitone");
        if (inScale(cMajor, p)) require(q == p, "An in-scale note is untouched");
    }
    require(toScale(cMajor, 61) == 60 && toScale(cMajor, 66) == 65 && toScale(cMajor, 70) == 69, "C major: ties go down");
    require(toScale(dMajor, 65) == 64 && toScale(dMajor, 60) == 59 && toScale(dMajor, 62) == 62, "D major: ties go down, degrees stay");
    // A harmonic minor's augmented second (F to G#) leaves G two semitones from F and one from G#.
    require(toScale(aHarmonic, 67) == 68 && toScale(aHarmonic, 66) == 65, "Harmonic minor: the nearest degree, not the lower");
    // D102 Scale quantize (2026-11-13): Up and Down take the next degree that way, at the edges the nearest.
    require(toScale(cMajor, 61, ScaleDirection::up) == 62 && toScale(cMajor, 61, ScaleDirection::down) == 60
                && toScale(aHarmonic, 66, ScaleDirection::up) == 68 && toScale(aHarmonic, 67, ScaleDirection::down) == 65
                && toScale(cMajor, 62, ScaleDirection::up) == 62 && toScale(cMajor, 61, ScaleDirection::nearest) == 60,
            "Up and Down move to the next scale pitch; in-scale notes stay");
    require(toScale(aHarmonic, 127, ScaleDirection::up) == 125 && toScale(dMajor, 0, ScaleDirection::down) == 1,
            "Past 127 or below 0 the nearest in-range degree is used");
    for (int m = 0; m < modeCount; ++m)
        for (int key = 0; key < 12; ++key)
            for (int p = 0; p < 128; ++p)
                require(inScale({ key, static_cast<Mode>(m) }, toScale({ key, static_cast<Mode>(m) }, p)), "Every mode and key lands on the scale");
    // E-flat harmonic minor lacks C and C#; A harmonic minor lacks F# and G, and its G# is above 127.
    require(toScale({ 3, Mode::harmonicMinor }, 0) == 2 && toScale(aHarmonic, 127) == 125, "The range edges take the nearest in-range degree");
}

int main()
{
    try
    {
        names();
        recognition();
        scales();
        timelines();
        voicing();
        rhythm();
        playback();
        pianoRoll();
        voiceSplit();
        scaleQuantise();
        std::cout << "Chord tests passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
