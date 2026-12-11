#pragma once
// D120: what the composer sets for the printed score and parts, saved with the project. Plain data, its state form
// and the instrument family a track name stands for.
#include "MusicXml.h"
#include <juce_data_structures/juce_data_structures.h>
#include <map>
#include <set>
#include <vector>

namespace composer::print
{
struct Paper
{
    const char* name;
    int width, height; // Portrait, tenths of a millimetre.
};
inline constexpr Paper papers[] { { "A4", 2100, 2970 }, { "A3", 2970, 4200 }, { "US Letter", 2159, 2794 }, { "Tabloid", 2794, 4318 } };

// The layout rules of a kind of document: the full score has its own, the parts share theirs.
struct Page
{
    int paper = 0; // Index into `papers`.
    bool landscape = false;
    int margin = 12;       // Millimetres.
    double staff = 5.0;    // Millimetres from the top to the bottom line of a staff.
    int barsPerSystem = 0; // 0 = automatic.
    int width() const { return landscape ? papers[paper].height : papers[paper].width; }
    int height() const { return landscape ? papers[paper].width : papers[paper].height; }
    bool operator==(const Page&) const = default;
};

// The bars that start a forced system or page, by project bar number.
struct Breaks
{
    std::set<int> system, page;
    bool operator==(const Breaks&) const = default;
};

// One staff of the full score and one part: a track, or several merged.
struct Instrument
{
    juce::String name;
    juce::StringArray tracks; // Track ids.
    bool included = true;
    bool operator==(const Instrument&) const = default;
};

struct Settings
{
    Page score, parts { 0, false, 12, 7.0, 0 };
    std::map<juce::String, Breaks> breaks; // By document key.
    juce::String title, subtitle, composer, arranger, date, cue, copyright, footer;
    bool pageNumbers = true, dateOnFirstPage = true;
    bool rehearsalMarks = true, chords = false, timecode = false, transposedScore = false, loopRange = false;
    bool hideEmptyStaves = false; // The full score only.
    std::vector<Instrument> instruments; // In score order.

    // The document `instrument` (-1: the full score) keeps its breaks under this.
    juce::String documentKey(int instrument) const
    {
        return instrument >= 0 && instrument < static_cast<int>(instruments.size())
                   ? instruments[static_cast<size_t>(instrument)].tracks[0] : juce::String("score");
    }
    bool operator==(const Settings&) const = default;
};

// One document ready to be engraved, and the timecode of its bars by bar number when it is shown.
struct Source
{
    musicxml::Document document;
    std::map<int, juce::String> timecodes;
    bool operator==(const Source&) const = default;
};

inline const juce::Identifier stateType("SCORELAYOUT");

inline juce::String barList(const std::set<int>& bars)
{
    juce::StringArray text;
    for (const auto bar : bars) text.add(juce::String(bar));
    return text.joinIntoString(",");
}
inline std::set<int> barsFrom(const juce::String& text)
{
    std::set<int> bars;
    for (const auto& token : juce::StringArray::fromTokens(text, ",", {}))
        if (token.getIntValue() > 0) bars.insert(token.getIntValue());
    return bars;
}

inline juce::ValueTree toState(const Settings& s)
{
    juce::ValueTree state(stateType);
    const auto set = [&state](const char* name, const juce::var& value) { state.setProperty(name, value, nullptr); };
    set("title", s.title); set("subtitle", s.subtitle); set("composer", s.composer); set("arranger", s.arranger);
    set("date", s.date); set("cue", s.cue); set("copyright", s.copyright); set("footer", s.footer);
    set("pageNumbers", s.pageNumbers); set("dateOnFirstPage", s.dateOnFirstPage); set("rehearsalMarks", s.rehearsalMarks);
    set("chords", s.chords); set("timecode", s.timecode); set("transposedScore", s.transposedScore); set("loopRange", s.loopRange);
    set("hideEmptyStaves", s.hideEmptyStaves);
    for (const auto* page : { &s.score, &s.parts })
    {
        juce::ValueTree child("PAGE");
        child.setProperty("kind", page == &s.score ? "score" : "parts", nullptr);
        child.setProperty("paper", page->paper, nullptr);
        child.setProperty("landscape", page->landscape, nullptr);
        child.setProperty("margin", page->margin, nullptr);
        child.setProperty("staff", page->staff, nullptr);
        child.setProperty("barsPerSystem", page->barsPerSystem, nullptr);
        state.appendChild(child, nullptr);
    }
    for (const auto& [document, breaks] : s.breaks)
    {
        if (breaks.system.empty() && breaks.page.empty()) continue;
        juce::ValueTree child("BREAKS");
        child.setProperty("document", document, nullptr);
        child.setProperty("system", barList(breaks.system), nullptr);
        child.setProperty("page", barList(breaks.page), nullptr);
        state.appendChild(child, nullptr);
    }
    for (const auto& instrument : s.instruments)
    {
        juce::ValueTree child("INSTRUMENT");
        child.setProperty("name", instrument.name, nullptr);
        child.setProperty("tracks", instrument.tracks.joinIntoString(","), nullptr);
        child.setProperty("included", instrument.included, nullptr);
        state.appendChild(child, nullptr);
    }
    return state;
}

// A state from a project file: every value is bounded.
inline Settings fromState(const juce::ValueTree& state)
{
    Settings s;
    if (!state.isValid()) return s;
    const auto text = [&state](const char* name) { return state[name].toString(); };
    s.title = text("title"); s.subtitle = text("subtitle"); s.composer = text("composer"); s.arranger = text("arranger");
    s.date = text("date"); s.cue = text("cue"); s.copyright = text("copyright"); s.footer = text("footer");
    const auto flag = [&state](const char* name, bool& value) { value = state.getProperty(name, value); };
    flag("pageNumbers", s.pageNumbers); flag("dateOnFirstPage", s.dateOnFirstPage); flag("rehearsalMarks", s.rehearsalMarks);
    flag("chords", s.chords); flag("timecode", s.timecode); flag("transposedScore", s.transposedScore); flag("loopRange", s.loopRange);
    flag("hideEmptyStaves", s.hideEmptyStaves);
    for (const auto& child : state)
    {
        if (child.hasType("PAGE"))
        {
            auto& page = child["kind"].toString() == "parts" ? s.parts : s.score;
            page.paper = juce::jlimit(0, static_cast<int>(std::size(papers)) - 1, static_cast<int>(child["paper"]));
            page.landscape = child["landscape"];
            page.margin = juce::jlimit(5, 40, static_cast<int>(child.getProperty("margin", page.margin)));
            page.staff = juce::jlimit(4.0, 9.0, static_cast<double>(child.getProperty("staff", page.staff)));
            page.barsPerSystem = juce::jlimit(0, 32, static_cast<int>(child["barsPerSystem"]));
        }
        else if (child.hasType("BREAKS"))
            s.breaks[child["document"].toString()] = { barsFrom(child["system"].toString()), barsFrom(child["page"].toString()) };
        else if (child.hasType("INSTRUMENT"))
        {
            Instrument instrument;
            instrument.name = child["name"].toString();
            instrument.tracks = juce::StringArray::fromTokens(child["tracks"].toString(), ",", {});
            instrument.included = child.getProperty("included", true);
            if (!instrument.tracks.isEmpty()) s.instruments.push_back(instrument);
        }
    }
    return s;
}

// The families the full score brackets, read from the instrument's name (English or Italian).
enum class Family { woodwinds, brass, percussion, keyboards, voices, strings, other };

inline Family familyOf(const juce::String& name)
{
    const auto n = name.toLowerCase();
    const auto has = [&n](std::initializer_list<const char*> words)
    {
        for (const auto* word : words)
            if (n.contains(word)) return true;
        return false;
    };
    // Order matters: "corno inglese" is a woodwind, "bass clarinet" is not a string.
    if (has({ "flute", "flaut", "piccolo", "ottavino", "oboe", "english horn", "cor anglais", "corno inglese", "clarin", "bassoon", "fagott", "sax" }))
        return Family::woodwinds;
    if (has({ "horn", "corno", "corni", "trumpet", "tromb", "tuba", "cornet", "flugel", "brass", "ottoni" })) return Family::brass;
    if (has({ "timpani", "percussion", "drum", "cymbal", "glockenspiel", "xylophone", "marimba", "vibraphone", "tubular" }))
        return Family::percussion;
    if (has({ "piano", "celesta", "harp", "arpa", "organ", "cembalo", "keyboard" })) return Family::keyboards;
    if (has({ "violin", "viola", "viole", "cell", "contrabas", "contrabbas", "double bass", "string", "archi" })) return Family::strings;
    if (has({ "soprano", "alto", "tenor", "baritone", "choir", "coro", "voice", "voce", "vocal" })) return Family::voices;
    return has({ "bass" }) ? Family::strings : Family::other;
}

inline juce::String familyName(Family family)
{
    static const char* const names[] { "Woodwinds", "Brass", "Percussion", "Keyboards", "Voices", "Strings", "Other" };
    return names[static_cast<int>(family)];
}
}
