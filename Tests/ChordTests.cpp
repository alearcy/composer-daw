// D06.1 — the pure chord model: names, parsing, recognition, scales, numerals and the lane rules.
#include "ChordMap.h"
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
}

int main()
{
    try
    {
        names();
        recognition();
        scales();
        timelines();
        std::cout << "Chord tests passed\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
