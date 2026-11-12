#pragma once
#include <juce_core/juce_core.h>
#include <algorithm>
#include <array>
#include <bit>
#include <optional>
#include <vector>

namespace composer::chord
{
// D06: chords and scales as plain values, so the chord lane, the editor, recognition and (later)
// voicing share one harmony model. Positions are project beats.

enum class Quality { major, minor, diminished, augmented, sus2, sus4, power };
// The extension level; `majorSeventh` turns the seventh of 7/9/11/13 into a major seventh.
enum class Extension { none, sixth, seventh, ninth, eleventh, thirteenth, add9, sixNine };
enum Alteration { flat5 = 1, sharp5 = 2, flat9 = 4, sharp9 = 8, sharp11 = 16, flat13 = 32 };
inline constexpr int alterationCount = 6;

struct Chord
{
    int root = 0;          // pitch class 0..11, C = 0
    Quality quality = Quality::major;
    Extension extension = Extension::none;
    bool majorSeventh = false;
    int alterations = 0;   // Alteration bits
    int bass = -1;         // pitch class of a slash bass, -1 = the root
    bool operator==(const Chord&) const = default;
};

enum class Mode { major, naturalMinor, harmonicMinor, melodicMinor, dorian, phrygian, lydian, mixolydian, locrian };
inline constexpr int modeCount = 9;

struct Scale
{
    int key = 0; // tonic pitch class
    Mode mode = Mode::major;
    bool operator==(const Scale&) const = default;
};

// A chord on the chord lane: it sounds from start to end. Ids are stable and never renumbered.
struct Event
{
    int id = 0;
    double start = 0, end = 0;
    Chord chord;
    // D06.2: written with the explicit inversion of the write settings, never led from the previous chord.
    bool lockInversion = false;
    bool operator==(const Event&) const = default;
};

// A scale change: in force from start until the next one.
struct ScaleEvent
{
    int id = 0;
    double start = 0;
    Scale scale;
    bool operator==(const ScaleEvent&) const = default;
};

inline constexpr double epsilon = 1.0e-6;
inline constexpr int minimumHeight = 40, maximumHeight = 160, defaultHeight = 56, collapsedHeight = 20;

inline int wrap(int pitchClass) { return ((pitchClass % 12) + 12) % 12; }

// ---- Scales -------------------------------------------------------------------------------------

inline const std::array<int, 7>& steps(Mode mode)
{
    static const std::array<std::array<int, 7>, modeCount> table { {
        { 0, 2, 4, 5, 7, 9, 11 }, { 0, 2, 3, 5, 7, 8, 10 }, { 0, 2, 3, 5, 7, 8, 11 }, { 0, 2, 3, 5, 7, 9, 11 },
        { 0, 2, 3, 5, 7, 9, 10 }, { 0, 1, 3, 5, 7, 8, 10 }, { 0, 2, 4, 6, 7, 9, 11 }, { 0, 2, 4, 5, 7, 9, 10 },
        { 0, 1, 3, 5, 6, 8, 10 } } };
    return table[static_cast<size_t>(mode)];
}

inline juce::String modeName(Mode mode)
{
    static const char* names[] { "major", "natural minor", "harmonic minor", "melodic minor", "Dorian",
                                 "Phrygian", "Lydian", "Mixolydian", "Locrian" };
    return names[static_cast<int>(mode)];
}

inline bool inScale(const Scale& scale, int pitchClass)
{
    const auto& s = steps(scale.mode);
    return std::find(s.begin(), s.end(), wrap(pitchClass - scale.key)) != s.end();
}

// Sharps or flats from the key signature of the scale's relative major; C major (and its modes)
// uses the common mixed spelling C# Eb F# Ab Bb. Harmonic and melodic minor follow natural minor.
inline bool prefersSharps(const Scale& scale, int pitchClass)
{
    static const int offsets[] { 0, 9, 9, 9, 2, 4, 5, 7, 11 };
    const auto tonic = wrap(scale.key - offsets[static_cast<int>(scale.mode)]);
    if (tonic == 0) return pitchClass == 1 || pitchClass == 6;
    return tonic == 7 || tonic == 2 || tonic == 9 || tonic == 4 || tonic == 11 || tonic == 6;
}

inline juce::String noteName(int pitchClass, bool sharps)
{
    static const char* sharp[] { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    static const char* flat[] { "C", "Db", "D", "Eb", "E", "F", "Gb", "G", "Ab", "A", "Bb", "B" };
    return (sharps ? sharp : flat)[wrap(pitchClass)];
}
// A tone of the scale takes its degree's letter (G# in A harmonic minor, E# in F# major); any other
// pitch class follows the key signature.
inline juce::String noteName(int pitchClass, const Scale& scale)
{
    const auto& s = steps(scale.mode);
    const auto found = std::find(s.begin(), s.end(), wrap(pitchClass - scale.key));
    const auto fallback = noteName(pitchClass, prefersSharps(scale, wrap(pitchClass)));
    if (found == s.end()) return fallback;
    static const juce::String letters = "CDEFGAB";
    static const int naturals[] { 0, 2, 4, 5, 7, 9, 11 };
    const auto tonic = noteName(scale.key, prefersSharps(scale, wrap(scale.key)));
    const auto letter = (letters.indexOfChar(tonic[0]) + static_cast<int>(found - s.begin())) % 7;
    auto offset = wrap(pitchClass - naturals[letter]);
    if (offset > 6) offset -= 12;
    if (offset < -1 || offset > 1) return fallback;
    return juce::String::charToString(letters[letter]) + (offset == 1 ? "#" : offset == -1 ? "b" : "");
}

inline juce::String scaleName(const Scale& scale)
{
    // The tonic of a scale is spelled by its own key signature (F# major, Bb minor).
    return noteName(scale.key, scale) + " " + modeName(scale.mode);
}

// ---- Chord tones --------------------------------------------------------------------------------

inline std::vector<int> intervals(const Chord& c)
{
    std::vector<int> result;
    switch (c.quality)
    {
        case Quality::major: result = { 0, 4, 7 }; break;
        case Quality::minor: result = { 0, 3, 7 }; break;
        case Quality::diminished: result = { 0, 3, 6 }; break;
        case Quality::augmented: result = { 0, 4, 8 }; break;
        case Quality::sus2: result = { 0, 2, 7 }; break;
        case Quality::sus4: result = { 0, 5, 7 }; break;
        case Quality::power: return { 0, 7 };
    }
    const int seventh = c.majorSeventh ? 11 : c.quality == Quality::diminished ? 9 : 10;
    switch (c.extension)
    {
        case Extension::none: break;
        case Extension::sixth: result.push_back(9); break;
        case Extension::seventh: result.push_back(seventh); break;
        case Extension::ninth: result.insert(result.end(), { seventh, 14 }); break;
        case Extension::eleventh: result.insert(result.end(), { seventh, 14, 17 }); break;
        // A thirteenth leaves out the eleventh, as it is voiced in practice.
        case Extension::thirteenth: result.insert(result.end(), { seventh, 14, 21 }); break;
        case Extension::add9: result.push_back(14); break;
        case Extension::sixNine: result.insert(result.end(), { 9, 14 }); break;
    }
    const auto replace = [&result](int from, int to)
    {
        std::erase(result, from);
        if (std::find(result.begin(), result.end(), to) == result.end()) result.push_back(to);
    };
    if (c.alterations & flat5) replace(7, 6);
    if (c.alterations & sharp5) replace(7, 8);
    if (c.alterations & flat9) replace(14, 13);
    if (c.alterations & sharp9) replace(14, 15);
    if (c.alterations & sharp11) replace(17, 18);
    if (c.alterations & flat13) replace(21, 20);
    std::sort(result.begin(), result.end());
    return result;
}

// Pitch classes as a 12-bit mask, the root's bit included; the slash bass is added as a tone.
inline int mask(const Chord& c)
{
    int bits = 0;
    for (const auto i : intervals(c)) bits |= 1 << wrap(c.root + i);
    if (c.bass >= 0) bits |= 1 << wrap(c.bass);
    return bits;
}

// The pitch classes in close root position, bass first when it differs from the root.
inline std::vector<int> pitchClasses(const Chord& c)
{
    std::vector<int> result;
    if (c.bass >= 0 && wrap(c.bass) != wrap(c.root)) result.push_back(wrap(c.bass));
    for (const auto i : intervals(c))
        if (std::find(result.begin(), result.end(), wrap(c.root + i)) == result.end()) result.push_back(wrap(c.root + i));
    return result;
}

// ---- Names --------------------------------------------------------------------------------------

// Everything after the root letter and before the slash: "maj7", "m7b5", "7(b9)", "6/9", "sus4".
inline juce::String suffix(const Chord& c)
{
    if (c.quality == Quality::power) return "5";
    const bool hasSeventh = c.extension == Extension::seventh || c.extension == Extension::ninth
                         || c.extension == Extension::eleventh || c.extension == Extension::thirteenth;
    juce::String degree;
    switch (c.extension)
    {
        case Extension::none: break;
        case Extension::sixth: degree = "6"; break;
        case Extension::seventh: degree = "7"; break;
        case Extension::ninth: degree = "9"; break;
        case Extension::eleventh: degree = "11"; break;
        case Extension::thirteenth: degree = "13"; break;
        case Extension::add9: degree = "add9"; break;
        case Extension::sixNine: degree = "6/9"; break;
    }
    juce::String text;
    switch (c.quality)
    {
        case Quality::major: text = hasSeventh && c.majorSeventh ? "maj" + degree : degree; break;
        case Quality::minor: text = hasSeventh && c.majorSeventh ? "m(maj" + degree + ")" : "m" + degree; break;
        case Quality::diminished: text = hasSeventh && c.majorSeventh ? "dim(maj" + degree + ")" : "dim" + degree; break;
        case Quality::augmented: text = hasSeventh && c.majorSeventh ? "aug(maj" + degree + ")" : "aug" + degree; break;
        case Quality::sus2: case Quality::sus4:
            text = (hasSeventh && c.majorSeventh ? "maj" + degree : degree) + (c.quality == Quality::sus2 ? "sus2" : "sus4");
            break;
        case Quality::power: break;
    }
    // b5/#5 follow an extension directly (m7b5, 7#5); every other alteration goes in parentheses.
    static const char* names[] { "b5", "#5", "b9", "#9", "#11", "b13" };
    juce::StringArray bracketed;
    for (int i = 0; i < alterationCount; ++i)
    {
        if (!(c.alterations & (1 << i))) continue;
        if (i < 2 && c.extension != Extension::none) text << names[i];
        else bracketed.add(names[i]);
    }
    if (!bracketed.isEmpty()) text << "(" << bracketed.joinIntoString(",") << ")";
    return text;
}

inline juce::String name(const Chord& c, const Scale& spelling = {})
{
    auto text = noteName(c.root, spelling) + suffix(c);
    if (c.bass >= 0 && wrap(c.bass) != wrap(c.root)) text << "/" << noteName(c.bass, spelling);
    return text;
}

// Every chord the builder can make, root C, no bass: the shared table for parsing and recognition.
inline const std::vector<Chord>& templates()
{
    static const std::vector<Chord> table = []
    {
        std::vector<Chord> all;
        for (int q = 0; q <= static_cast<int>(Quality::power); ++q)
            for (int e = 0; e <= static_cast<int>(Extension::sixNine); ++e)
                for (int major = 0; major < 2; ++major)
                    for (int alt = 0; alt < (1 << alterationCount); ++alt)
                    {
                        Chord c { 0, static_cast<Quality>(q), static_cast<Extension>(e), major == 1, alt, -1 };
                        const bool seventh = c.extension == Extension::seventh || c.extension == Extension::ninth
                                          || c.extension == Extension::eleventh || c.extension == Extension::thirteenth;
                        if (c.quality == Quality::power && (e != 0 || major || alt)) continue;
                        if (c.majorSeventh && !seventh) continue;
                        if ((alt & flat5) && (alt & sharp5)) continue;
                        // Fifth alterations need a fifth to alter; 9/11/13 ones need no extension.
                        if ((alt & (flat5 | sharp5)) && (c.quality == Quality::diminished || c.quality == Quality::augmented)) continue;
                        if (std::popcount(static_cast<unsigned>(alt)) > 2) continue;
                        all.push_back(c);
                    }
        return all;
    }();
    return table;
}

namespace detail
{
inline std::optional<int> parseNote(const juce::String& text, int& length)
{
    if (text.isEmpty()) return {};
    static const int letters[] { 9, 11, 0, 2, 4, 5, 7 }; // A..G
    const auto letter = juce::CharacterFunctions::toUpperCase(text[0]);
    if (letter < 'A' || letter > 'G') return {};
    int pc = letters[letter - 'A'];
    length = 1;
    if (text.length() > 1 && (text[1] == '#' || text[1] == 'b'))
    {
        pc += text[1] == '#' ? 1 : -1;
        length = 2;
    }
    return wrap(pc);
}
inline juce::String normalised(juce::String body)
{
    body = body.removeCharacters(" ");
    if (body.startsWith("min") && !body.startsWith("mi(")) body = "m" + body.substring(3);
    if (body.startsWith("-")) body = "m" + body.substring(1);
    if (body.startsWith("M7") || body.startsWith("M9")) body = "maj" + body.substring(1);
    if (body == "maj" || body == "M") body = {};
    if (body.startsWith(juce::String::fromUTF8("ø"))) body = "m7b5" + body.fromFirstOccurrenceOf("7", false, false);
    if (body.startsWith(juce::String::fromUTF8("°"))) body = "dim" + body.substring(1);
    if (body.startsWith("+")) body = "aug" + body.substring(1);
    return body;
}
}

// Reads a jazz/pop chord name. A slash names the bass unless it belongs to "6/9".
inline std::optional<Chord> parse(const juce::String& input)
{
    auto text = input.trim();
    int length = 0;
    const auto root = detail::parseNote(text, length);
    if (!root) return {};
    auto body = text.substring(length);
    int bass = -1;
    const auto slash = body.lastIndexOfChar('/');
    if (slash >= 0 && !(slash > 0 && body[slash - 1] == '6' && body.substring(slash + 1).startsWith("9")))
    {
        int bassLength = 0;
        const auto parsed = detail::parseNote(body.substring(slash + 1), bassLength);
        if (!parsed || slash + 1 + bassLength != body.length()) return {};
        bass = *parsed;
        body = body.substring(0, slash);
    }
    body = detail::normalised(body);
    for (auto candidate : templates())
        if (suffix(candidate) == body)
        {
            candidate.root = *root;
            candidate.bass = bass == *root ? -1 : bass;
            return candidate;
        }
    return {};
}

// ---- Recognition --------------------------------------------------------------------------------

namespace detail
{
// Lower is more common: plain triads, then sevenths, then added tones and alterations.
inline int complexity(const Chord& c)
{
    static const int extension[] { 0, 2, 1, 3, 4, 5, 3, 4 };
    static const int quality[] { 0, 0, 2, 2, 2, 2, 1 };
    // A half-diminished seventh (m7b5) is as common as any seventh chord.
    if (c.quality == Quality::minor && c.extension == Extension::seventh && !c.majorSeventh && c.alterations == flat5) return 2;
    return extension[static_cast<int>(c.extension)] + quality[static_cast<int>(c.quality)]
         + 3 * std::popcount(static_cast<unsigned>(c.alterations));
}
}

// The most common name for the pitches held (MIDI note numbers): the lowest note is the bass.
// Fewer than two pitch classes, or a set no chord matches, names nothing.
namespace detail
{
// The builder's table as pitch-class masks above C with their complexity, built once, so
// recognition compares integers and allocates nothing.
struct Shape { Chord chord; int mask = 0, complexity = 0; };
inline const std::vector<Shape>& shapes()
{
    static const std::vector<Shape> table = []
    {
        std::vector<Shape> all;
        for (const auto& c : templates())
        {
            int tones = 0;
            for (const auto i : intervals(c)) tones |= 1 << wrap(i);
            all.push_back({ c, tones, complexity(c) });
        }
        return all;
    }();
    return table;
}
inline int rotate(int mask, int by) { by = wrap(by); return ((mask << by) | (mask >> (12 - by))) & 0xfff; }
}

inline std::optional<Chord> recognise(const std::vector<int>& pitches)
{
    if (pitches.empty()) return {};
    int held = 0;
    for (const auto p : pitches) held |= 1 << wrap(p);
    if (std::popcount(static_cast<unsigned>(held)) < 2) return {};
    const int bass = wrap(*std::min_element(pitches.begin(), pitches.end()));
    std::optional<Chord> best;
    int bestScore = 0;
    for (int root = 0; root < 12; ++root)
    {
        if (!(held & (1 << root))) continue;
        const int relative = detail::rotate(held, -root);
        for (const auto& shape : detail::shapes())
        {
            if (shape.mask != relative) continue;
            const int score = shape.complexity + (bass == root ? 0 : 2);
            if (best && score >= bestScore) continue;
            best = shape.chord;
            best->root = root;
            best->bass = bass == root ? -1 : bass;
            bestScore = score;
        }
    }
    return best;
}

// The chord whose tones are exactly `intervalsFromRoot` above `root`, from the builder's table.
inline std::optional<Chord> fromIntervals(int root, std::vector<int> intervalsFromRoot)
{
    int wanted = 0;
    for (const auto i : intervalsFromRoot) wanted |= 1 << wrap(i);
    const detail::Shape* best = nullptr;
    for (const auto& shape : detail::shapes())
        if (shape.mask == wanted && (!best || shape.complexity < best->complexity)) best = &shape;
    if (!best) return {};
    auto result = best->chord;
    result.root = wrap(root);
    return result;
}

// The triads (or seventh chords) built on each degree of the scale, I to VII.
inline std::vector<Chord> diatonic(const Scale& scale, bool sevenths)
{
    std::vector<Chord> result;
    const auto& s = steps(scale.mode);
    for (int degree = 0; degree < 7; ++degree)
    {
        std::vector<int> tones;
        for (int k = 0; k < (sevenths ? 4 : 3); ++k)
        {
            const int index = degree + 2 * k;
            tones.push_back(s[static_cast<size_t>(index % 7)] + (index >= 7 ? 12 : 0) - s[static_cast<size_t>(degree)]);
        }
        if (const auto c = fromIntervals(scale.key + s[static_cast<size_t>(degree)], tones)) result.push_back(*c);
    }
    return result;
}

// The roman numeral in the scale: "V7", "ii9", "viiø7", "Imaj7/E". Empty when any tone of the chord
// (its slash bass included) is outside the scale.
inline juce::String numeral(const Chord& c, const Scale& scale)
{
    for (const auto pc : pitchClasses(c))
        if (!inScale(scale, pc)) return {};
    const auto& s = steps(scale.mode);
    const auto degree = static_cast<int>(std::find(s.begin(), s.end(), wrap(c.root - scale.key)) - s.begin());
    static const char* upper[] { "I", "II", "III", "IV", "V", "VI", "VII" };
    juce::String roman = upper[degree];
    const bool minorThird = c.quality == Quality::minor || c.quality == Quality::diminished;
    if (minorThird) roman = roman.toLowerCase();
    auto rest = suffix(c);
    if (c.quality == Quality::minor && c.extension == Extension::seventh && c.alterations == flat5 && !c.majorSeventh)
        rest = juce::String::fromUTF8("ø7");
    else if (c.quality == Quality::minor) rest = rest.substring(1);
    else if (c.quality == Quality::diminished) rest = rest.replace("dim", juce::String::fromUTF8("°"));
    else if (c.quality == Quality::augmented) rest = rest.replace("aug", "+");
    auto text = roman + rest;
    if (c.bass >= 0 && wrap(c.bass) != wrap(c.root)) text << "/" << noteName(c.bass, scale);
    return text;
}

// ---- Timelines ----------------------------------------------------------------------------------

inline int firstFreeId(const std::vector<int>& used)
{
    for (int id = 1;; ++id)
        if (std::find(used.begin(), used.end(), id) == used.end()) return id;
}

inline std::vector<Event> sorted(std::vector<Event> events)
{
    std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b)
    { return a.start != b.start ? a.start < b.start : a.id < b.id; });
    return events;
}

inline std::vector<ScaleEvent> sorted(std::vector<ScaleEvent> scales)
{
    std::stable_sort(scales.begin(), scales.end(), [](const ScaleEvent& a, const ScaleEvent& b)
    { return a.start != b.start ? a.start < b.start : a.id < b.id; });
    return scales;
}

// The chord sounding at `beat`, if any.
inline std::optional<Event> at(const std::vector<Event>& events, double beat)
{
    for (const auto& e : events)
        if (beat >= e.start - epsilon && beat < e.end - epsilon) return e;
    return {};
}

// The scale in force at `beat`: the last change at or before it. Before the first change C major is
// in force, the implicit change at bar 1 every document starts with.
inline Scale scaleAt(const std::vector<ScaleEvent>& scales, double beat)
{
    const auto ordered = sorted(scales);
    Scale found {};
    for (const auto& s : ordered)
        if (s.start <= beat + epsilon) found = s.scale;
    return found;
}

// The lane never overlaps: the `placed` events win and every other event they cover is trimmed
// (an earlier one ends where a placed one starts, a later one starts where it ends) or removed when
// nothing is left. Events shorter than `minimum` are refused by the caller, not here.
inline std::vector<Event> place(const std::vector<Event>& existing, const std::vector<Event>& placed)
{
    std::vector<Event> result;
    for (auto e : existing)
    {
        if (std::any_of(placed.begin(), placed.end(), [&e](const Event& p) { return p.id == e.id; })) continue;
        bool keep = true;
        for (const auto& p : placed)
        {
            if (p.end <= e.start + epsilon || p.start >= e.end - epsilon) continue;
            if (e.start < p.start - epsilon) e.end = p.start;
            else if (e.end > p.end + epsilon) e.start = p.end;
            else { keep = false; break; }
        }
        if (keep && e.end > e.start + epsilon) result.push_back(e);
    }
    result.insert(result.end(), placed.begin(), placed.end());
    return sorted(result);
}

// Successive chords from a sequence of (beat, chord-or-nothing) readings, as armed recording hears
// them: a change starts a new event at its beat and ends the previous one there; nothing held ends
// the current one. Equal consecutive chords extend.
struct Recorder
{
    std::vector<Event> events;
    std::optional<Chord> current;
    void hear(double beat, const std::optional<Chord>& chord)
    {
        if (chord == current) return;
        if (current && !events.empty()) events.back().end = beat;
        current = chord;
        if (chord) events.push_back({ 0, beat, beat, *chord });
    }
    std::vector<Event> finish(double beat)
    {
        if (current && !events.empty()) events.back().end = beat;
        current.reset();
        std::erase_if(events, [](const Event& e) { return e.end <= e.start + epsilon; });
        return std::exchange(events, {});
    }
};
}
