#pragma once
// D06.2 — Play via: the chord lane heard through an instrument track.
//
// The message thread voices the lane with the last write settings and publishes the notes as an
// immutable snapshot for the target track; a node in that track's graph (ChordPlaybackNode.h) turns
// them into sample-accurate MIDI beside the track's own parts. Nothing is written into the parts.
// The audio thread only reads the snapshot: no allocation, no lock (SnapshotHandoff.h).
#include "ChordVoicing.h"
#include "SnapshotHandoff.h"
#include <array>

namespace composer::chordPlayback
{
struct Note
{
    double start = 0, end = 0; // project beats
    int pitch = 60, velocity = 72;
};

// A note on (velocity > 0) or a note off (velocity 0) at a beat.
struct Event
{
    double beat = 0;
    int pitch = 60, velocity = 0;
};

struct Snapshot
{
    std::vector<Note> notes;   // for a locate: what sounds at a beat
    std::vector<Event> events; // ascending beat; at one beat the offs come before the ons
    juce::uint32 serial = 0;   // tells a republished snapshot apart, even at a reused address
};

// Message thread.
inline std::shared_ptr<const Snapshot> build (const std::vector<chord::VoicedNote>& voiced)
{
    static juce::uint32 serials = 0;
    auto snapshot = std::make_shared<Snapshot>();
    snapshot->serial = ++serials;
    for (const auto& n : voiced)
    {
        if (n.pitch < 0 || n.pitch > 127 || ! (n.length > 0)) continue;
        const int velocity = std::clamp (n.velocity, 1, 127);
        snapshot->notes.push_back ({ n.start, n.start + n.length, n.pitch, velocity });
        snapshot->events.push_back ({ n.start, n.pitch, velocity });
        snapshot->events.push_back ({ n.start + n.length, n.pitch, 0 });
    }
    std::stable_sort (snapshot->events.begin(), snapshot->events.end(), [] (const Event& a, const Event& b)
    {
        if (a.beat != b.beat) return a.beat < b.beat;
        return a.velocity == 0 && b.velocity != 0;
    });
    return snapshot;
}

// The pitches this source holds on the instrument, so every note on gets its note off.
struct Held
{
    std::array<juce::uint64, 2> bits {};
    bool holds (int pitch) const noexcept { return (bits[(size_t) (pitch >> 6)] & ((juce::uint64) 1 << (pitch & 63))) != 0; }
    void set (int pitch, bool on) noexcept
    {
        const auto mask = (juce::uint64) 1 << (pitch & 63);
        if (on) bits[(size_t) (pitch >> 6)] |= mask; else bits[(size_t) (pitch >> 6)] &= ~mask;
    }
    bool any() const noexcept { return (bits[0] | bits[1]) != 0; }
};

// The most note ons one block may add; note offs are never dropped.
inline constexpr int maximumOnsPerBlock = 512;

// Audio thread: the messages of one block over the beats [from, to). emit (pitch, velocity, fraction)
// gets velocity 0 for a note off and the position inside the block as 0..1. A stopped transport or
// a missing snapshot releases what is held; `locate` (a jump, a start, a new snapshot) releases it
// and starts the notes already sounding at `from`.
template <typename Emit>
inline void block (const Snapshot* snapshot, Held& held, bool playing, bool locate, double from, double to, Emit&& emit)
{
    const auto releaseAll = [&held, &emit]
    {
        if (! held.any()) return;
        for (int pitch = 0; pitch < 128; ++pitch)
            if (held.holds (pitch)) emit (pitch, 0, 0.0);
        held.bits = {};
    };
    if (snapshot == nullptr || ! playing || ! (to > from)) { releaseAll(); return; }
    int ons = 0;
    if (locate)
    {
        releaseAll();
        for (const auto& note : snapshot->notes)
            if (note.start < from && note.end > from && ! held.holds (note.pitch) && ons < maximumOnsPerBlock)
            {
                emit (note.pitch, note.velocity, 0.0);
                held.set (note.pitch, true);
                ++ons;
            }
    }
    const auto& events = snapshot->events;
    auto it = std::lower_bound (events.begin(), events.end(), from, [] (const Event& e, double beat) { return e.beat < beat; });
    for (; it != events.end() && it->beat < to; ++it)
    {
        const double fraction = (it->beat - from) / (to - from);
        if (it->velocity == 0)
        {
            if (! held.holds (it->pitch)) continue;
            emit (it->pitch, 0, fraction);
            held.set (it->pitch, false);
            continue;
        }
        if (ons >= maximumOnsPerBlock) continue;
        if (held.holds (it->pitch)) emit (it->pitch, 0, fraction); // never two ons without an off between
        emit (it->pitch, it->velocity, fraction);
        held.set (it->pitch, true);
        ++ons;
    }
}

// What the node of a track remembers between blocks. It belongs to the track, not to one graph, so
// a rebuilt graph still knows which notes it has to release. Touched by the audio thread only, by
// the one node of the track that is processing.
struct TrackState
{
    Held held;
    double lastEnd = 0;
    juce::uint32 lastSerial = 0, sourceID = 0;
    bool wasPlaying = false;
};

// Message thread (graph building).
inline std::shared_ptr<TrackState> stateFor (juce::int64 trackID)
{
    static juce::CriticalSection mutex;
    static std::vector<std::pair<juce::int64, std::shared_ptr<TrackState>>> states;
    const juce::ScopedLock lock (mutex);
    for (auto& [id, state] : states)
        if (id == trackID) return state;
    states.emplace_back (trackID, std::make_shared<TrackState>());
    return states.back().second;
}

using Slot = handoff::Slot<Snapshot>;
using Registry = handoff::Registry<Snapshot>;
using handoff::acquire;
using handoff::release;
}
