#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <optional>
#include <vector>

namespace tracktion { inline namespace engine { class MidiInputDevice; } }
// D65 build-local accessors (Source/RetrospectiveBufferAccess.inl, compiled inside Tracktion's playback TU).
// Both take the buffer's own spin lock briefly; the MIDI thread only try-locks it, so it never waits.
namespace tracktion { inline namespace engine {
struct ComposerRetrospectiveSummary { int size = 0; double last = 0; };
ComposerRetrospectiveSummary composerRetrospectiveSummary(MidiInputDevice&);
juce::Array<juce::MidiMessage> composerRetrospectiveMessages(MidiInputDevice&);
} }

// D65: choosing and placing the last phrase from Tracktion's retrospective MIDI buffer.
// Message-thread only. Times are Tracktion global stream seconds unless named "edit".
namespace composer::capture
{
constexpr double phraseGapSeconds = 2.0, windowSeconds = 60.0;

// One stretch of uninterrupted transport state. A Play, Stop or locate starts the next one.
struct Segment
{
    double start = 0;
    bool playing = false;
    double offset = 0; // edit seconds (unlooped) minus stream seconds, while playing
    bool looping = false;
    double loopStart = 0, loopEnd = 0;
    bool sameMapping(const Segment& other) const
    {
        if (playing != other.playing) return false;
        if (!playing) return true;
        return std::abs(offset - other.offset) < 0.02 && looping == other.looping
            && (!looping || (std::abs(loopStart - other.loopStart) < 1.0e-6 && std::abs(loopEnd - other.loopEnd) < 1.0e-6));
    }
};

struct Phrase
{
    juce::MidiMessageSequence sequence; // seconds from editStart
    double editStart = 0, editEnd = 0;
    int notes = 0;
};

namespace detail
{
struct Note { double start, end; int channel, pitch; juce::uint8 velocity, release; };
inline bool kept(const juce::MidiMessage& m)
{
    return m.isNoteOnOrOff() || m.isController() || m.isPitchWheel() || m.isAftertouch() || m.isChannelPressure();
}
}

// messages: the buffer copy, oldest first. notBefore: anything at or before it was consumed or belongs
// to a take. now: the stream time of the request. playhead: the edit position used when stopped.
inline std::optional<Phrase> select(const juce::Array<juce::MidiMessage>& messages, const std::vector<Segment>& segments,
                                    double notBefore, double now, double playhead)
{
    using detail::Note;
    const double floor = std::max(notBefore, now - windowSeconds);
    double lastAttack = -1;
    for (const auto& m : messages)
        if (m.isNoteOn() && m.getTimeStamp() > floor && m.getTimeStamp() <= now) lastAttack = m.getTimeStamp();
    if (lastAttack < 0) return std::nullopt;
    int seg = -1;
    for (int i = 0; i < static_cast<int>(segments.size()); ++i)
        if (segments[(size_t) i].start <= lastAttack) seg = i;
    if (seg < 0) return std::nullopt; // played before the transport was observed: no reliable mapping
    const auto& segment = segments[(size_t) seg];
    const double from = std::max(floor, segment.start);
    const double to = seg + 1 < static_cast<int>(segments.size()) ? std::min(now, segments[(size_t) seg + 1].start) : now;

    // Pair notes inside the segment; a retrigger closes the previous note, a held note ends at `to`.
    std::vector<Note> notes;
    std::map<int, size_t> open;
    std::vector<juce::MidiMessage> others;
    for (const auto& m : messages)
    {
        const double t = m.getTimeStamp();
        if (t <= from || t > to || !detail::kept(m)) continue;
        if (!m.isNoteOnOrOff()) { others.push_back(m); continue; }
        const int key = m.getChannel() * 128 + m.getNoteNumber();
        if (auto it = open.find(key); it != open.end())
        {
            notes[it->second].end = t;
            if (m.isNoteOff()) notes[it->second].release = m.getVelocity();
            open.erase(it);
        }
        if (m.isNoteOn())
        {
            open[key] = notes.size();
            notes.push_back({ t, to, m.getChannel(), m.getNoteNumber(), m.getVelocity(), 64 });
        }
    }
    if (notes.empty()) return std::nullopt;

    // The phrase starts after the last silence of at least phraseGapSeconds with no note held.
    size_t first = 0;
    double held = notes[0].end, gapStart = from;
    for (size_t i = 1; i < notes.size(); ++i)
    {
        if (notes[i].start - held >= phraseGapSeconds) { first = i; gapStart = held; }
        held = std::max(held, notes[i].end);
    }
    notes.erase(notes.begin(), notes.begin() + (std::ptrdiff_t) first);
    others.erase(std::remove_if(others.begin(), others.end(), [&](const auto& m) { return m.getTimeStamp() <= gapStart; }), others.end());

    // Map to edit seconds: where it was played, or from the playhead when the transport was stopped.
    const double anchor = notes.front().start;
    double pass = 0, passEnd = 0, loopLength = segment.loopEnd - segment.loopStart;
    const bool folds = segment.playing && segment.looping && loopLength > 0;
    const auto passOf = [&](double unlooped)
    { return unlooped < segment.loopStart ? -1.0 : std::floor((unlooped - segment.loopStart) / loopLength); };
    if (folds)
    {
        // Only the most recent loop pass: the one holding the last attack (D66 revisits takes).
        pass = passOf(notes.back().start + segment.offset);
        passEnd = pass < 0 ? segment.loopStart : segment.loopStart + (pass + 1) * loopLength;
        notes.erase(std::remove_if(notes.begin(), notes.end(), [&](const Note& n) { return passOf(n.start + segment.offset) != pass; }), notes.end());
        others.erase(std::remove_if(others.begin(), others.end(), [&](const auto& m)
            { return m.getTimeStamp() + segment.offset >= passEnd; }), others.end());
    }
    const double firstAttack = notes.front().start;
    const auto toEdit = [&](double stream)
    {
        if (!segment.playing) return playhead + (stream - anchor);
        const double unlooped = stream + segment.offset;
        if (!folds) return unlooped;
        return std::min(unlooped, passEnd) - (pass > 0 ? pass * loopLength : 0.0);
    };
    Phrase phrase;
    phrase.editStart = std::max(0.0, toEdit(firstAttack));
    phrase.editEnd = phrase.editStart;
    for (const auto& n : notes)
    {
        const double start = toEdit(n.start) - phrase.editStart, end = toEdit(n.end) - phrase.editStart;
        if (end <= start) continue;
        phrase.sequence.addEvent(juce::MidiMessage::noteOn(n.channel, n.pitch, n.velocity), start);
        phrase.sequence.addEvent(juce::MidiMessage::noteOff(n.channel, n.pitch, n.release), end);
        phrase.editEnd = std::max(phrase.editEnd, phrase.editStart + end);
        ++phrase.notes;
    }
    if (phrase.notes == 0) return std::nullopt;
    // Controllers set before the first attack (pedal, modulation) land on it, so the part starts with the music.
    for (auto m : others)
    {
        // addEvent adds its argument to the message's own time, so place the copy explicitly.
        m.setTimeStamp(std::max(0.0, toEdit(std::max(m.getTimeStamp(), firstAttack)) - phrase.editStart));
        // A pedal release after the last note-off must stay inside the part.
        phrase.editEnd = std::max(phrase.editEnd, phrase.editStart + m.getTimeStamp());
        phrase.sequence.addEvent(m);
    }
    phrase.sequence.sort();
    phrase.sequence.updateMatchedPairs();
    return phrase;
}
}
