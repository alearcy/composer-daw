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

void writeAttributes(XmlElement& measure, const Part& part, const score::Score& written, size_t index)
{
    const auto& bar = written.bars[index];
    const bool first = index == 0;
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

// The directions of one part, by measure, each list in time order.
std::vector<std::vector<Direction>> directionsOf(const Document& document, size_t index, const score::Score& written)
{
    const auto& part = document.parts[index];
    std::vector<std::vector<Direction>> result(written.bars.size());
    const int end = written.bars.back().start + written.bars.back().length;
    // `closing` places a position on a bar line at the end of the earlier measure (a hairpin or word that stops there).
    auto add = [&](double beat, std::unique_ptr<XmlElement> element, bool closing = false)
    {
        const int at = ticks(beat);
        if (at < 0 || at > end || (at == end && !closing)) return;
        size_t bar = 0;
        while (bar + 1 < written.bars.size() && (closing ? written.bars[bar + 1].start < at : written.bars[bar + 1].start <= at)) ++bar;
        result[bar].push_back({ at - written.bars[bar].start, std::move(element) });
    };
    if (index == 0)
    {
        double previous = -1;
        for (size_t i = 0; i < document.tempos.size(); ++i)
        {
            const auto& tempo = document.tempos[i];
            if (std::abs(tempo.bpm - previous) > 0.005) add(tempo.beat, metronome(tempo.bpm));
            previous = tempo.bpm;
            if (tempo.ramp && i + 1 < document.tempos.size() && std::abs(document.tempos[i + 1].bpm - tempo.bpm) > 0.005)
                add(tempo.beat, direction("above", words(document.tempos[i + 1].bpm < tempo.bpm ? "rit." : "accel.")));
        }
        for (const auto& harmony : document.harmony)
            add(harmony.beat, harmonyElement(harmony));
    }
    juce::String previous;
    for (const auto& [beat, name] : part.articulations)
    {
        if (name.isEmpty() || name.equalsIgnoreCase(previous)) continue;
        if (previous.startsWithIgnoreCase("pizz") && !name.startsWithIgnoreCase("pizz") && !name.equalsIgnoreCase("arco"))
            add(beat, direction("above", words("arco")));
        if (markFor(name).group == nullptr) add(beat, direction("above", words(name)));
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
    auto* list = child(root, "part-list");
    for (size_t i = 0; i < document.parts.size(); ++i)
    {
        auto* entry = child(*list, "score-part");
        entry->setAttribute("id", "P" + juce::String((int) i + 1));
        child(*entry, "part-name", document.parts[i].name);
    }
    for (size_t i = 0; i < document.parts.size(); ++i)
    {
        const auto& part = document.parts[i];
        const auto& written = scores[i];
        const auto slurs = slursOf(part, written);
        auto directions = directionsOf(document, i, written);
        auto* element = child(root, "part");
        element->setAttribute("id", "P" + juce::String((int) i + 1));
        for (size_t b = 0; b < written.bars.size(); ++b)
        {
            auto* measure = child(*element, "measure");
            measure->setAttribute("number", (int) b + 1);
            writeAttributes(*measure, part, written, b);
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
        }
    }
    return root.toString();
}
}
