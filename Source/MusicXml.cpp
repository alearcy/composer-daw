#include "MusicXml.h"
#include <algorithm>
#include <cmath>
#include <set>

namespace composer::musicxml
{
namespace
{
using juce::XmlElement;
constexpr int tpq = score::ticksPerQuarter;
const char* const steps[] { "C", "D", "E", "F", "G", "A", "B" };

XmlElement* child(XmlElement& parent, const char* tag) { return parent.createNewChildElement(tag); }
XmlElement* child(XmlElement& parent, const char* tag, const juce::String& text)
{
    auto* element = child(parent, tag);
    element->addTextElement(text);
    return element;
}
XmlElement* child(XmlElement& parent, const char* tag, int value) { return child(parent, tag, juce::String(value)); }

int ticks(double quarters) { return juce::roundToInt(quarters * tpq); }

const char* typeName(int value)
{
    switch (value)
    {
        case 1: return "whole";
        case 2: return "half";
        case 4: return "quarter";
        case 8: return "eighth";
        case 16: return "16th";
        case 32: return "32nd";
        default: return "64th";
    }
}

// The mark an articulation name stands for; empty when the name is written as text.
struct Mark
{
    const char* group = nullptr; // "articulations", "ornaments" or "slur".
    const char* tag = nullptr;
};
Mark markFor(const juce::String& name)
{
    const auto n = name.trim().toLowerCase();
    if (n == "staccato" || n == "spiccato") return { "articulations", "staccato" };
    if (n == "staccatissimo") return { "articulations", "staccatissimo" };
    if (n == "tenuto") return { "articulations", "tenuto" };
    if (n == "accent") return { "articulations", "accent" };
    if (n == "marcato") return { "articulations", "strong-accent" };
    if (n == "trill") return { "ornaments", "trill-mark" };
    if (n == "tremolo") return { "ornaments", "tremolo" };
    if (n == "legato") return { "slur", "slur" };
    return {};
}

juce::String articulationAt(const Part& part, double beat)
{
    juce::String name;
    for (const auto& [at, value] : part.articulations)
        if (at <= beat + 0.01) name = value;
    return name;
}

bool isShort(const juce::String& name)
{
    const auto n = name.trim().toLowerCase();
    return n == "staccato" || n == "spiccato" || n == "staccatissimo";
}

// Something written between the notes of a measure, at `tick` from its start.
struct Direction
{
    int tick = 0;
    std::unique_ptr<XmlElement> element;
};

std::unique_ptr<XmlElement> direction(const char* placement, std::unique_ptr<XmlElement> type, int staff = 1)
{
    auto result = std::make_unique<XmlElement>("direction");
    result->setAttribute("placement", placement);
    child(*result, "direction-type")->addChildElement(type.release());
    child(*result, "staff", staff);
    return result;
}
std::unique_ptr<XmlElement> words(const juce::String& text)
{
    auto element = std::make_unique<XmlElement>("words");
    element->addTextElement(text);
    return element;
}

std::unique_ptr<XmlElement> metronome(double bpm)
{
    const auto text = std::abs(bpm - std::round(bpm)) < 0.05 ? juce::String(juce::roundToInt(bpm)) : juce::String(bpm, 1);
    auto element = std::make_unique<XmlElement>("metronome");
    child(*element, "beat-unit", "quarter");
    child(*element, "per-minute", text);
    auto result = direction("above", std::move(element));
    child(*result, "sound")->setAttribute("tempo", text);
    return result;
}

// A change of tempo as the page names it: one jump, or a rallentando or accelerando from `start` to `end`.
struct TempoChange
{
    double start, end, from, to;
    bool glide;
};

// A drawn tempo curve is many small steps: changes in one direction no more than a quarter apart are one change.
std::vector<TempoChange> tempoChanges(const std::vector<Tempo>& tempos)
{
    std::vector<TempoChange> result;
    for (size_t i = 0; i < tempos.size(); ++i)
    {
        const bool ramp = tempos[i].ramp && i + 1 < tempos.size();
        const bool step = i > 0 && !tempos[i - 1].ramp;
        for (const bool glide : { false, true })
        {
            if (glide ? !ramp : !step) continue;
            const TempoChange next { tempos[i].beat, tempos[glide ? i + 1 : i].beat, tempos[glide ? i : i - 1].bpm,
                                     tempos[glide ? i + 1 : i].bpm, glide };
            if (std::abs(next.to - next.from) <= 0.005) continue;
            if (!result.empty() && next.start - result.back().end <= 1.0 + 1.0e-6
                && (result.back().to > result.back().from) == (next.to > next.from))
            {
                result.back().end = next.end;
                result.back().to = next.to;
                result.back().glide = result.back().glide || next.glide;
            }
            else
                result.push_back(next);
        }
    }
    return result;
}

std::unique_ptr<XmlElement> harmonyElement(const Harmony& h)
{
    auto result = std::make_unique<XmlElement>("harmony");
    auto* root = child(*result, "root");
    child(*root, "root-step", steps[h.rootStep]);
    if (h.rootAlter != 0) child(*root, "root-alter", h.rootAlter);
    child(*result, "kind", h.kind)->setAttribute("text", h.text);
    if (h.bassStep >= 0)
    {
        auto* bass = child(*result, "bass");
        child(*bass, "bass-step", steps[h.bassStep]);
        if (h.bassAlter != 0) child(*bass, "bass-alter", h.bassAlter);
    }
    return result;
}

// Where a slur starts and stops: (staff, bar, voice, event).
using Place = std::tuple<int, int, int, int>;
struct Slurs
{
    std::set<Place> starts, stops;
};

Slurs slursOf(const Part& part, const score::Score& written)
{
    // Where each source note is first and last written.
    std::map<int, std::pair<Place, Place>> places;
    for (int s = 0; s < (int) written.staves.size(); ++s)
        for (int b = 0; b < (int) written.staves[(size_t) s].bars.size(); ++b)
        {
            const auto& voices = written.staves[(size_t) s].bars[(size_t) b].voices;
            for (int v = 0; v < (int) voices.size(); ++v)
                for (int e = 0; e < (int) voices[(size_t) v].events.size(); ++e)
                    for (const auto& head : voices[(size_t) v].events[(size_t) e].heads)
                    {
                        const Place at { s, b, voices[(size_t) v].index, e };
                        auto [found, added] = places.try_emplace(head.sourceId, at, at);
                        if (!added) found->second.second = at;
                    }
        }
    auto notes = part.input.notes;
    std::stable_sort(notes.begin(), notes.end(), [](const auto& a, const auto& b) { return a.start < b.start; });
    const bool fromPlaying = part.slurs && written.staves.size() == 1;
    Slurs result;
    const score::SourceNote* first = nullptr;
    const score::SourceNote* last = nullptr;
    auto close = [&]
    {
        if (first != nullptr && last != first && places.count(first->id) != 0 && places.count(last->id) != 0)
        {
            const auto from = places[first->id].first, to = places[last->id].second;
            // A slur stays on one staff and voice.
            if (std::get<0>(from) == std::get<0>(to) && std::get<2>(from) == std::get<2>(to) && from != to)
            {
                result.starts.insert(from);
                result.stops.insert(to);
            }
        }
        first = last = nullptr;
    };
    for (const auto& note : notes)
    {
        if (places.count(note.id) == 0) continue;
        bool joined = false;
        if (last != nullptr && note.start > last->start + 0.01)
        {
            const auto before = articulationAt(part, last->start), here = articulationAt(part, note.start);
            const auto overlap = last->start + last->length - note.start;
            const bool legato = before.equalsIgnoreCase("legato") && here.equalsIgnoreCase("legato") && overlap > -0.25;
            const bool played = fromPlaying && overlap > 0.001 && overlap < 0.5 * std::min(last->length, note.length)
                             && !isShort(before) && !isShort(here);
            joined = legato || played;
        }
        if (!joined)
        {
            close();
            first = &note;
        }
        last = &note;
    }
    close();
    return result;
}

void writeAttributes(XmlElement& measure, const Part& part, const score::Score& written, size_t index, size_t begin)
{
    const auto& bar = written.bars[index];
    const bool first = index == begin;
    const bool newKey = first || !(bar.key == written.bars[index - 1].key);
    if (!first && !newKey && !bar.meterChange) return;
    auto* attributes = child(measure, "attributes");
    if (first) child(*attributes, "divisions", tpq);
    if (newKey)
    {
        auto* key = child(*attributes, "key");
        child(*key, "fifths", bar.key.fifths);
        child(*key, "mode", bar.key.minor ? "minor" : "major");
    }
    if (first || bar.meterChange)
    {
        auto* time = child(*attributes, "time");
        child(*time, "beats", bar.numerator);
        child(*time, "beat-type", bar.denominator);
    }
    if (!first) return;
    if (written.staves.size() > 1) child(*attributes, "staves", (int) written.staves.size());
    for (size_t s = 0; s < written.staves.size(); ++s)
    {
        auto* clef = child(*attributes, "clef");
        clef->setAttribute("number", (int) s + 1);
        const auto kind = written.staves[s].clef;
        using score::Clef;
        child(*clef, "sign", kind == Clef::treble ? "G" : kind == Clef::bass ? "F" : kind == Clef::rhythm ? "percussion" : "C");
        if (kind != Clef::rhythm)
            child(*clef, "line", kind == Clef::treble ? 2 : kind == Clef::alto ? 3 : 4);
    }
    if (written.staves.front().clef == score::Clef::rhythm)
        child(*child(*attributes, "staff-details"), "staff-lines", 1);
    if (part.transposition != 0)
    {
        // The diatonic step that goes with each chromatic distance within an octave.
        static const int diatonic[] { 0, 1, 1, 2, 2, 3, 3, 4, 5, 5, 6, 6 };
        const int sounding = -part.transposition, rest = sounding % 12, octaves = sounding / 12;
        auto* transpose = child(*attributes, "transpose");
        child(*transpose, "diatonic", (rest < 0 ? -1 : 1) * diatonic[std::abs(rest)]);
        child(*transpose, "chromatic", rest);
        if (octaves != 0) child(*transpose, "octave-change", octaves);
    }
}

struct VoiceContext
{
    const Part& part;
    const Slurs& slurs;
    const score::Score& written;
    int staff, bar;
};

void writeVoice(XmlElement& measure, const VoiceContext& context, const score::Voice& voice, bool twoVoices,
                std::vector<Direction>* directions)
{
    const auto& bar = context.written.bars[(size_t) context.bar];
    const bool rhythm = context.written.staves[(size_t) context.staff].clef == score::Clef::rhythm;
    size_t next = 0;
    int ottava = 0;
    auto octaveShift = [&](const char* type, int octaves)
    {
        auto element = std::make_unique<XmlElement>("octave-shift");
        element->setAttribute("type", type);
        element->setAttribute("size", std::abs(octaves) == 2 ? 15 : 8);
        auto result = direction(octaves > 0 ? "above" : "below", std::move(element), context.staff + 1);
        measure.addChildElement(result.release());
    };
    for (int e = 0; e < (int) voice.events.size(); ++e)
    {
        const auto& event = voice.events[(size_t) e];
        if (directions != nullptr)
            while (next < directions->size() && (*directions)[next].tick < event.start + event.duration)
            {
                auto& pending = (*directions)[next++];
                if (const auto offset = pending.tick - event.start; offset > 0)
                {
                    // <offset> precedes <staff> in a direction and follows <bass> in a harmony.
                    auto value = std::make_unique<XmlElement>("offset");
                    value->addTextElement(juce::String(offset));
                    if (auto* staff = pending.element->getChildByName("staff"))
                    {
                        int at = 0;
                        for (auto* c : pending.element->getChildIterator()) { if (c == staff) break; ++at; }
                        pending.element->insertChildElement(value.release(), at);
                    }
                    else pending.element->addChildElement(value.release());
                }
                measure.addChildElement(pending.element.release());
            }
        const int wanted = event.rest ? 0 : event.ottava;
        if (wanted != ottava)
        {
            if (ottava != 0) octaveShift("stop", ottava);
            if (wanted != 0) octaveShift(wanted > 0 ? "down" : "up", wanted);
            ottava = wanted;
        }
        const Place place { context.staff, context.bar, voice.index, e };
        const auto count = event.rest ? 1 : (int) event.heads.size();
        for (int h = 0; h < count; ++h)
        {
            auto* note = child(measure, "note");
            const score::Head* head = event.rest ? nullptr : &event.heads[(size_t) h];
            if (h > 0) child(*note, "chord");
            if (event.rest)
            {
                auto* rest = child(*note, "rest");
                if (event.wholeBarRest) rest->setAttribute("measure", "yes");
            }
            else if (rhythm)
            {
                auto* unpitched = child(*note, "unpitched");
                child(*unpitched, "display-step", "B");
                child(*unpitched, "display-octave", 4);
            }
            else
            {
                auto* pitch = child(*note, "pitch");
                child(*pitch, "step", steps[head->pitch.step]);
                if (head->pitch.alter != 0) child(*pitch, "alter", head->pitch.alter);
                child(*pitch, "octave", head->pitch.octave);
            }
            child(*note, "duration", event.duration);
            if (head != nullptr)
            {
                if (head->tiedFromPrevious) child(*note, "tie")->setAttribute("type", "stop");
                if (head->tieToNext) child(*note, "tie")->setAttribute("type", "start");
            }
            child(*note, "voice", context.staff * 4 + voice.index + 1);
            if (!event.wholeBarRest)
            {
                child(*note, "type", typeName(event.value));
                for (int d = 0; d < event.dots; ++d) child(*note, "dot");
            }
            if (head != nullptr && head->showAccidental)
            {
                static const char* const names[] { "flat-flat", "flat", "natural", "sharp", "double-sharp" };
                child(*note, "accidental", names[juce::jlimit(-2, 2, head->pitch.alter) + 2]);
            }
            if (event.tupletActual > 0)
            {
                auto* modification = child(*note, "time-modification");
                child(*modification, "actual-notes", event.tupletActual);
                child(*modification, "normal-notes", event.tupletNormal);
            }
            if (twoVoices && !event.rest) child(*note, "stem", voice.index == 0 ? "up" : "down");
            if (context.written.staves.size() > 1) child(*note, "staff", context.staff + 1);
            if (event.beamGroup >= 0 && h == 0)
            {
                const bool before = e > 0 && voice.events[(size_t) e - 1].beamGroup == event.beamGroup;
                const bool after = e + 1 < (int) voice.events.size() && voice.events[(size_t) e + 1].beamGroup == event.beamGroup;
                child(*note, "beam", before ? (after ? "continue" : "end") : "begin")->setAttribute("number", 1);
            }

            auto notations = std::make_unique<XmlElement>("notations");
            if (head != nullptr)
            {
                if (head->tiedFromPrevious) child(*notations, "tied")->setAttribute("type", "stop");
                if (head->tieToNext) child(*notations, "tied")->setAttribute("type", "start");
            }
            if (event.tupletActual > 0 && h == 0)
            {
                auto sameTuplet = [&](int other) { return other >= 0 && other < (int) voice.events.size()
                    && voice.events[(size_t) other].tupletActual > 0 && voice.events[(size_t) other].tupletGroup == event.tupletGroup; };
                if (!sameTuplet(e - 1)) child(*notations, "tuplet")->setAttribute("type", "start");
                if (!sameTuplet(e + 1)) child(*notations, "tuplet")->setAttribute("type", "stop");
            }
            if (h == 0 && context.slurs.stops.count(place) != 0) child(*notations, "slur")->setAttribute("type", "stop");
            if (h == 0 && context.slurs.starts.count(place) != 0) child(*notations, "slur")->setAttribute("type", "start");
            if (h == 0 && !event.rest && head != nullptr && !head->tiedFromPrevious)
            {
                const double beat = static_cast<double>(bar.start + event.start) / tpq;
                const auto mark = markFor(articulationAt(context.part, beat));
                if (mark.group != nullptr && juce::String(mark.group) != "slur")
                {
                    auto* tag = child(*child(*notations, mark.group), mark.tag);
                    if (juce::String(mark.tag) == "tremolo")
                    {
                        tag->setAttribute("type", "single");
                        tag->addTextElement("3");
                    }
                }
            }
            if (notations->getNumChildElements() > 0) note->addChildElement(notations.release());
        }
    }
    if (ottava != 0) octaveShift("stop", ottava);
    if (directions != nullptr)
        while (next < directions->size()) measure.addChildElement((*directions)[next++].element.release());
}

bool silent(const score::Score& written, size_t bar)
{
    for (const auto& staff : written.staves)
        for (const auto& voice : staff.bars[bar].voices)
            for (const auto& event : voice.events)
                if (!event.rest) return false;
    return true;
}

// The directions of one part, by measure, each list in time order. `carriers` names the part that holds the score's
// own marks (tempo, chords, rehearsal marks, bar texts) in each bar.
std::vector<std::vector<Direction>> directionsOf(const Document& document, size_t index, const score::Score& written,
                                                 const std::vector<size_t>& carriers)
{
    const auto& part = document.parts[index];
    std::vector<std::vector<Direction>> result(written.bars.size());
    const int end = written.bars.back().start + written.bars.back().length;
    // `closing` places a position on a bar line at the end of the earlier measure (a hairpin or word that stops there).
    auto add = [&](double beat, std::unique_ptr<XmlElement> element, bool closing = false, bool shared = false)
    {
        const int at = ticks(beat);
        if (at < 0 || at > end || (at == end && !closing)) return;
        size_t bar = 0;
        while (bar + 1 < written.bars.size() && (closing ? written.bars[bar + 1].start < at : written.bars[bar + 1].start <= at)) ++bar;
        if (shared && carriers[bar] != index) return;
        result[bar].push_back({ at - written.bars[bar].start, std::move(element) });
    };
    const auto everyone = [&](double beat, std::unique_ptr<XmlElement> element) { add(beat, std::move(element), false, true); };
    double marked = -1;
    const auto mark = [&](double beat, double bpm)
    {
        if (std::abs(bpm - marked) > 0.005) everyone(beat, metronome(bpm));
        marked = bpm;
    };
    if (!document.tempos.empty()) mark(document.tempos.front().beat, document.tempos.front().bpm);
    for (const auto& change : tempoChanges(document.tempos))
    {
        // Steps all within one quarter read as a jump: only where they arrive is written.
        if (change.glide || change.end - change.start >= 1.0 - 1.0e-6)
        {
            mark(change.start, change.from);
            everyone(change.start, direction("above", words(change.to < change.from ? "rallentando" : "accelerando")));
        }
        mark(change.end, change.to);
    }
    for (const auto& harmony : document.harmony)
        everyone(harmony.beat, harmonyElement(harmony));
    for (const auto& [beat, text] : document.rehearsals)
    {
        auto mark = std::make_unique<XmlElement>("rehearsal");
        mark->addTextElement(text);
        everyone(beat, direction("above", std::move(mark)));
    }
    for (const auto& [number, text] : document.barTexts)
        if (const auto bar = number - document.firstBar; bar >= 0 && bar < (int) written.bars.size())
            everyone(static_cast<double>(written.bars[(size_t) bar].start) / tpq, direction("above", words(text)));
    juce::String previous;
    for (const auto& [beat, name] : part.articulations)
    {
        if (name.equalsIgnoreCase(previous)) continue;
        if (previous.startsWithIgnoreCase("pizz") && !name.startsWithIgnoreCase("pizz") && !name.equalsIgnoreCase("arco"))
            add(beat, direction("above", words("arco")));
        if (name.isNotEmpty() && markFor(name).group == nullptr) add(beat, direction("above", words(name)));
        previous = name;
    }
    for (const auto& mark : part.dynamics)
    {
        if (!mark.hairpin())
        {
            auto element = std::make_unique<XmlElement>("dynamics");
            child(*element, dynamics::names[mark.value]);
            add(mark.beat, direction("below", std::move(element)));
            continue;
        }
        auto wedge = [](const char* type)
        {
            auto element = std::make_unique<XmlElement>("wedge");
            element->setAttribute("type", type);
            return element;
        };
        const auto from = std::max(0.0, mark.beat), to = std::min(mark.beat + mark.length, static_cast<double>(end) / tpq);
        if (to <= from) continue;
        add(from, direction("below", wedge(mark.value == 1 ? "diminuendo" : "crescendo")));
        add(to, direction("below", wedge("stop")), true);
    }
    for (auto& measure : result)
        std::stable_sort(measure.begin(), measure.end(), [](const auto& a, const auto& b) { return a.tick < b.tick; });
    return result;
}

// The runs of two or more empty bars, by first bar. A run ends before anything the player must see where it happens.
std::map<size_t, int> multiRestsOf(const Document& document, const score::Score& written,
                                   const std::vector<std::vector<Direction>>& directions, size_t begin, size_t last)
{
    const auto empty = [&](size_t bar) { return silent(written, bar); };
    const auto marked = [&](size_t bar)
    {
        const auto number = document.firstBar + (int) bar;
        return !directions[bar].empty() || written.bars[bar].meterChange || !(written.bars[bar].key == written.bars[bar - 1].key)
            || document.systemBreaks.count(number) != 0 || document.pageBreaks.count(number) != 0;
    };
    // Verovio keeps only the tempo on a multiple rest: a bar with any other mark stays a bar of its own.
    const auto tempoOnly = [&](size_t bar)
    {
        for (const auto& direction : directions[bar])
            if (direction.element->getChildByName("sound") == nullptr) return false;
        return true;
    };
    std::map<size_t, int> result;
    for (size_t first = begin; first < last;)
    {
        size_t end = first + 1;
        if (empty(first) && tempoOnly(first))
            while (end < last && empty(end) && !marked(end)) ++end;
        if (end - first > 1) result[first] = (int) (end - first);
        first = end;
    }
    return result;
}
}

bool isSingleLine(const std::vector<score::SourceNote>& source)
{
    auto notes = source;
    std::stable_sort(notes.begin(), notes.end(), [](const auto& a, const auto& b) { return a.start < b.start; });
    for (size_t i = 1; i < notes.size(); ++i)
        if (notes[i - 1].start + notes[i - 1].length - notes[i].start > 0.5 * std::min(notes[i - 1].length, notes[i].length))
            return false;
    return true;
}

juce::String write(const Document& document)
{
    // Every part has the same measures: transcribe again those that came out shorter than the longest.
    std::vector<score::Score> scores;
    int longest = 0;
    for (const auto& part : document.parts)
    {
        scores.push_back(score::transcribe(part.input, part.settings));
        longest = std::max(longest, scores.back().bars.back().start + scores.back().bars.back().length);
    }
    for (size_t i = 0; i < scores.size(); ++i)
        if (scores[i].bars.back().start + scores[i].bars.back().length < longest)
        {
            auto input = document.parts[i].input;
            input.length = static_cast<double>(longest) / tpq;
            scores[i] = score::transcribe(input, document.parts[i].settings);
        }

    XmlElement root("score-partwise");
    root.setAttribute("version", "4.0");
    child(*child(root, "work"), "work-title", document.title);
    child(*child(*child(root, "identification"), "encoding"), "software", "Clef");
    // The engraver only keeps the room: the application draws the title block itself.
    for (int line = 0; line < document.headerLines; ++line)
    {
        auto* credit = child(root, "credit");
        credit->setAttribute("page", 1);
        auto* text = child(*credit, "credit-words", juce::String::charToString(0xa0));
        text->setAttribute("default-x", 0);
        text->setAttribute("default-y", 3000 - line * 40);
        text->setAttribute("valign", "top");
    }
    auto* list = child(root, "part-list");
    const auto group = [&list](size_t number, const char* type)
    {
        auto* element = child(*list, "part-group");
        element->setAttribute("type", type);
        element->setAttribute("number", (int) number + 1);
        return element;
    };
    // Verovio hides staves only in a score with two group symbols or more: two that draw nothing.
    const auto invisible = [&](const char* type)
    {
        if (!document.hideEmptyStaves) return;
        for (const auto number : { 90, 91 })
        {
            auto* element = group((size_t) number, type);
            if (juce::String(type) == "start") child(*element, "group-symbol", "none");
        }
    };
    invisible("start");
    for (size_t i = 0; i < document.parts.size(); ++i)
    {
        for (size_t g = 0; g < document.brackets.size(); ++g)
            if (document.brackets[g].first == (int) i)
            {
                auto* start = group(g, "start");
                child(*start, "group-symbol", "bracket");
                child(*start, "group-barline", "yes");
            }
        auto* entry = child(*list, "score-part");
        entry->setAttribute("id", "P" + juce::String((int) i + 1));
        child(*entry, "part-name", document.parts[i].name);
        // With staves hidden every system must say which are left.
        if (const auto& name = document.parts[i].name; document.hideEmptyStaves)
            child(*entry, "part-abbreviation", name.length() > 14 ? name.substring(0, 13).trimEnd() + "." : name);
        for (size_t g = 0; g < document.brackets.size(); ++g)
            if (document.brackets[g].second == (int) i) group(g, "stop");
    }
    invisible("stop");
    // A hidden staff takes its marks with it: they go on one that plays in their bar. Where none does, the first part
    // keeps them, and a note that does not print keeps its staff.
    std::vector<size_t> carriers(scores.front().bars.size(), 0);
    std::vector<bool> allSilent(carriers.size(), false);
    if (document.hideEmptyStaves)
        for (size_t b = 0; b < carriers.size(); ++b)
        {
            while (carriers[b] < scores.size() && silent(scores[carriers[b]], b)) ++carriers[b];
            if (carriers[b] == scores.size())
            {
                carriers[b] = 0;
                allSilent[b] = true;
            }
        }
    for (size_t i = 0; i < document.parts.size(); ++i)
    {
        const auto& part = document.parts[i];
        const auto& written = scores[i];
        const auto slurs = slursOf(part, written);
        auto directions = directionsOf(document, i, written, carriers);
        const auto count = written.bars.size();
        const auto begin = std::min(count - 1, (size_t) std::max(0, document.fromBar - document.firstBar));
        const auto end = document.toBar > 0 ? std::min(count, (size_t) std::max(0, document.toBar - document.firstBar + 1)) : count;
        const auto rests = document.multiRests && document.parts.size() == 1 ? multiRestsOf(document, written, directions, begin, end)
                                                                              : std::map<size_t, int>();
        auto* element = child(root, "part");
        element->setAttribute("id", "P" + juce::String((int) i + 1));
        for (size_t b = begin; b < end; ++b)
        {
            auto* measure = child(*element, "measure");
            const auto number = document.firstBar + (int) b;
            measure->setAttribute("number", number);
            const bool newPage = document.pageBreaks.count(number) != 0;
            if (i == 0 && b > begin && (newPage || document.systemBreaks.count(number) != 0))
                child(*measure, "print")->setAttribute(newPage ? "new-page" : "new-system", "yes");
            writeAttributes(*measure, part, written, b, begin);
            // Its own element: Verovio repeats the clef when it shares one with it.
            if (const auto found = rests.find(b); found != rests.end())
                child(*child(*child(*measure, "attributes"), "measure-style"), "multiple-rest", found->second);
            const bool holdsStaff = i == 0 && allSilent[b] && !directions[b].empty();
            bool firstVoice = true;
            for (size_t s = 0; s < written.staves.size(); ++s)
            {
                const auto& voices = written.staves[s].bars[b].voices;
                for (const auto& voice : voices)
                {
                    if (!firstVoice) child(*child(*measure, "backup"), "duration", written.bars[b].length);
                    writeVoice(*measure, { part, slurs, written, (int) s, (int) b }, voice, voices.size() > 1,
                               firstVoice ? &directions[b] : nullptr);
                    firstVoice = false;
                }
            }
            if (holdsStaff)
            {
                child(*child(*measure, "backup"), "duration", written.bars[b].length);
                auto* note = child(*measure, "note");
                note->setAttribute("print-object", "no");
                auto* pitch = child(*note, "pitch");
                child(*pitch, "step", "B");
                child(*pitch, "octave", 4);
                child(*note, "duration", written.bars[b].length);
                child(*note, "voice", 4);
                child(*note, "type", "whole");
            }
        }
    }
    return root.toString();
}
}
