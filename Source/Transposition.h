#pragma once
// D78 — the global transposition track as plain values, shared by the session, the lane, the playback node
// (TranspositionNode.h) and the audio part renderer. Events carry a semitone offset from their bar/beat until the
// next event; before the first event the offset is 0. Nothing written changes: the offset applies when notes
// sound. Positions are project beats.
#include "ChordMap.h"
#include "SnapshotHandoff.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <vector>

namespace composer::transpose
{
// On a track state, or a folder definition: present (true) when it plays as written.
inline const juce::Identifier excludedID { "composerTransposeExcluded" };

inline constexpr int minimum = -12, maximum = 12;
inline constexpr int defaultHeight = 34, minimumHeight = 26, maximumHeight = 80, collapsedHeight = 20;

struct Event
{
    int id = 0;
    double start = 0; // project beats
    int semitones = 0;
    bool operator==(const Event&) const = default;
};

inline int clampSemitones(int value) { return std::clamp(value, minimum, maximum); }

// The events by start; at one start the later in the list wins (the session never stores two there).
inline void sort(std::vector<Event>& events)
{
    std::stable_sort(events.begin(), events.end(), [](const Event& a, const Event& b) { return a.start < b.start; });
}

// The offset in force at `beat` in events sorted by start: the last event starting at or before it.
inline int offsetAt(const std::vector<Event>& events, double beat)
{
    int offset = 0;
    for (const auto& e : events)
    {
        if (e.start > beat + chord::epsilon) break;
        offset = e.semitones;
    }
    return offset;
}

inline bool anyNonZero(const std::vector<Event>& events)
{
    return std::any_of(events.begin(), events.end(), [](const Event& e) { return e.semitones != 0; });
}

// The text an event and the piano-roll badge read: "+3", "−2", "0".
inline juce::String offsetText(int semitones)
{
    if (semitones > 0) return "+" + juce::String(semitones);
    if (semitones < 0) return juce::String::fromUTF8("\xe2\x88\x92") + juce::String(-semitones); // minus sign
    return "0";
}

// The written scale as it sounds: its tonic moved by the offset, the same mode.
inline chord::Scale sounding(const chord::Scale& written, int semitones) { return { chord::wrap(written.key + semitones), written.mode }; }
// A written chord as it sounds: root and bass moved by the offset.
inline chord::Chord sounding(chord::Chord written, int semitones)
{
    written.root = chord::wrap(written.root + semitones);
    if (written.bass >= 0) written.bass = chord::wrap(written.bass + semitones);
    return written;
}

// ---- Audio parts ---------------------------------------------------------------------------------

// The pitch of a played audio copy: (seconds in the copy, semitones) from each change on, ascending; empty when it
// is 0 throughout. The first point is at 0.
using PitchCurve = std::vector<std::pair<double, int>>;

inline int pitchAt(const PitchCurve& curve, double seconds)
{
    int pitch = 0;
    for (const auto& [at, semitones] : curve)
    {
        if (at > seconds) break;
        pitch = semitones;
    }
    return pitch;
}

// ---- Playback ------------------------------------------------------------------------------------

// What a track's node reads: the events, or nothing when the track plays as written (excluded, or no non-zero
// event). Immutable once published.
struct Snapshot
{
    std::vector<Event> events; // sorted by start
};
using Slot = handoff::Slot<Snapshot>;
using Registry = handoff::Registry<Snapshot>;
using handoff::acquire;
using handoff::release;

// The sounding pitch each held note was started at, so its note off (and its pressure) reaches the same pitch
// whatever happens to the events meanwhile — the start decides. A dropped note (outside 0–127) is remembered so its
// note off is dropped too. Keys are (source, channel, written pitch); bounded, never allocates.
class HeldNotes
{
public:
    static constexpr int dropped = -1;
    // Records a note on; false when the table is full (the caller then drops the note).
    bool start(std::uint64_t key, int sounding) noexcept
    {
        const auto index = find(key, true);
        if (index < 0) return false;
        if (keys[static_cast<size_t>(index)] == 0) ++count;
        keys[static_cast<size_t>(index)] = key;
        values[static_cast<size_t>(index)] = static_cast<std::int8_t>(sounding);
        return true;
    }
    // The sounding pitch of a held note; `fallback` when it is not held.
    int soundingOf(std::uint64_t key, int fallback) const noexcept
    {
        const auto index = const_cast<HeldNotes*>(this)->find(key, false);
        return index >= 0 && keys[static_cast<size_t>(index)] == key ? values[static_cast<size_t>(index)] : fallback;
    }
    // Forgets a held note and returns its sounding pitch (`fallback` when it was not held).
    int stop(std::uint64_t key, int fallback) noexcept
    {
        const auto index = find(key, false);
        if (index < 0 || keys[static_cast<size_t>(index)] != key) return fallback;
        const int value = values[static_cast<size_t>(index)];
        erase(static_cast<size_t>(index));
        return value;
    }
    void clear() noexcept { keys.fill(0); count = 0; }
    size_t size() const noexcept { return count; }

    static std::uint64_t keyFor(std::uint32_t source, int channel, int pitch) noexcept
    {
        // Never 0 (the empty slot): the top bit is always set.
        return (std::uint64_t(1) << 63) | (std::uint64_t(source) << 16) | (std::uint64_t(channel & 0xff) << 8) | std::uint64_t(pitch & 0x7f);
    }

private:
    static constexpr size_t capacity = 4096; // a power of two
    static size_t hash(std::uint64_t key) noexcept
    {
        key = (key ^ (key >> 30)) * 0xbf58476d1ce4e5b9ULL;
        key = (key ^ (key >> 27)) * 0x94d049bb133111ebULL;
        return static_cast<size_t>(key ^ (key >> 31));
    }
    // The slot holding `key`, else (when `insert`) the first empty one; -1 when neither exists.
    int find(std::uint64_t key, bool insert) noexcept
    {
        const size_t first = hash(key) & (capacity - 1);
        for (size_t n = 0; n < capacity; ++n)
        {
            const size_t index = (first + n) & (capacity - 1);
            if (keys[index] == key) return static_cast<int>(index);
            if (keys[index] == 0) return insert ? static_cast<int>(index) : -1;
        }
        return -1;
    }
    // Back-shift deletion keeps every probe chain unbroken without tombstones.
    void erase(size_t hole) noexcept
    {
        keys[hole] = 0;
        --count;
        for (size_t scan = (hole + 1) & (capacity - 1); keys[scan] != 0; scan = (scan + 1) & (capacity - 1))
        {
            const size_t ideal = hash(keys[scan]) & (capacity - 1);
            if (((scan - ideal) & (capacity - 1)) >= ((hole - ideal) & (capacity - 1)))
            {
                keys[hole] = keys[scan];
                values[hole] = values[scan];
                keys[scan] = 0;
                hole = scan;
            }
        }
    }
    std::array<std::uint64_t, capacity> keys {};
    std::array<std::int8_t, capacity> values {};
    size_t count = 0;
};

// One message of a track's MIDI through the offset: what to send (pitch), or nothing. `offset` is the offset at
// the message's time. Note ons start a held note at their sounding pitch (dropped outside 0–127); note offs and
// polyphonic pressure follow the pitch their note started at; everything else passes unchanged.
enum class Kind { noteOn, noteOff, pressure, other };
struct Outcome
{
    bool send = true;
    int pitch = 0;
};
inline Outcome apply(HeldNotes& held, Kind kind, std::uint32_t source, int channel, int pitch, int offset) noexcept
{
    const auto key = HeldNotes::keyFor(source, channel, pitch);
    switch (kind)
    {
        case Kind::noteOn:
        {
            const int sounding = pitch + offset;
            const bool inRange = sounding >= 0 && sounding <= 127;
            if (!held.start(key, inRange ? sounding : HeldNotes::dropped)) return { false, pitch };
            return { inRange, sounding };
        }
        case Kind::noteOff:
        {
            const int sounding = held.stop(key, pitch + offset);
            return { sounding >= 0 && sounding <= 127, sounding };
        }
        case Kind::pressure:
        {
            const int sounding = held.soundingOf(key, pitch + offset);
            return { sounding >= 0 && sounding <= 127, sounding };
        }
        case Kind::other: break;
    }
    return { true, pitch };
}
}
