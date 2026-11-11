#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <memory>
#include <limits>
#include <vector>
#include "ArticulationPlayback.h"

// D59.3b: clip MIDI read ahead for a track's Articulation Split.
//
// The track's clip MIDI still reaches its rack at the normal time, so every other path plays as
// before. A feed node in the track graph (ClipAdvanceNode.h) also reads the same clips up to
// `readAhead` seconds early and hands those events, stamped with the reference sample where they
// belong, to the split through this channel. The split plays its clip notes from the channel, each
// output early by its own advance, and drops the normal-time copies; live input passes at once.
namespace composer::advance
{
inline constexpr double readAhead = 0.5; // the largest advance an output can take

// One clip event at its edit time; a note-on also knows when its note-off comes.
struct Timed
{
    double time = 0.0, offTime = 0.0;
    juce::MidiMessage message;
    composer::midi::AttackContext context;
};
using Timeline = std::vector<Timed>; // sorted by time

struct Event
{
    std::int64_t due = 0; // the reference sample where the event plays without advance
    juce::MidiMessage message;
    composer::midi::AttackContext context;
    double attackTime = std::numeric_limits<double>::quiet_NaN(), offTime = std::numeric_limits<double>::quiet_NaN();
};

// Written by the feed and then read by the split, both on the audio thread inside one block (the
// split is downstream of the feed), so plain fields are enough. Owned by the split, kept across
// graph rebuilds so a rebuild while playing does not look like a jump.
class Channel final : public juce::ReferenceCountedObject
{
public:
    using Ptr = juce::ReferenceCountedObjectPtr<Channel>;
    Channel() { events.reserve(4096); }

    std::uint64_t serial = 0;    // bumps every block the feed runs
    std::int64_t blockStart = 0; // reference sample of the block's start
    double sampleRate = 44100.0;
    int blockSamples = 0;
    bool reset = false;          // the playhead started, jumped or stopped: queued notes go
    bool advanced = true, overflow = false, rebuilt = false, unsupportedPath = false;
    double resetTime = 0.0;      // edit seconds where playback (re)started
    std::vector<Event> events;   // newly read this block, by due
    const Timeline* timeline = nullptr; // graph-owned; read only in a freshly fed block
    const midi::DirectionSnapshot* directions = nullptr;
    midi::Routes open;
    bool append(Event event)
    {
        if (events.size() >= static_cast<size_t>(midi::eventCapacity)) { overflow = true; return false; }
        events.push_back(std::move(event)); return true;
    }

    // The track's clip nodes, so the split knows which input messages arrive again from here.
    bool isClipSource(std::uint32_t id) const
    {
        if (id == 0) return false;
        for (auto source : sources) if (source == id) return true;
        return false;
    }
    void noteSource(std::uint32_t id)
    {
        if (id == 0 || isClipSource(id)) return;
        sources[next] = id; // a ring: clip nodes of older graphs never play again
        next = (next + 1) % sources.size();
    }

private:
    std::array<std::uint32_t, 64> sources {};
    size_t next = 0;
};
}
