#pragma once
// D31 — MIDI state chase on locate.
//
// Tracktion already re-sends, at a locate, the notes and the controller values of the clip that
// contains the new position. What it cannot know is the state left behind by the *earlier* clips of
// the same track: a pedal pressed in part 1 and never repeated in part 2. This file builds that
// per-track state on the message thread and hands it to the playback graph without locks or
// allocations on the audio thread.
//
// Only state that already lives in the Tracktion clips is read: no parallel controller model, no
// undo step, no document modification.
#include <juce_core/juce_core.h>
#include <tracktion_engine/tracktion_engine.h>
#include "ControllerRamps.h"
#include "SnapshotHandoff.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <memory>
#include <vector>

namespace composer::chase
{
namespace te = tracktion;

enum class Kind : juce::uint8 { controller = 0, pitchBend = 1, channelPressure = 2, polyAftertouch = 3 };

struct Event
{
    double time = 0;                                   // edit time, seconds
    int clip = 0;                                      // index into Snapshot::clips
    Kind kind = Kind::controller;
    int channel = 1;                                   // 1..16
    int number = 0;                                    // CC number, or note number for poly aftertouch
    int value = 0;                                     // CC/pressure 0..127, pitch bend 0..16383
};

struct Note
{
    double start = 0, end = 0;
    int channel = 1, pitch = 60;
};

struct ClipRange
{
    double start = 0, end = 0;
};

struct Snapshot
{
    std::vector<Event> events;      // ascending time
    std::vector<Note> notes;        // every note, used to decide which pitches are held
    std::vector<ClipRange> clips;   // parallel to Event::clip

    int clipAt (double time) const noexcept
    {
        for (int i = 0; i < static_cast<int> (clips.size()); ++i)
            if (time >= clips[(size_t) i].start - 1.0e-9 && time < clips[(size_t) i].end) return i;
        return -1;
    }
};

// RPN/NRPN plumbing is an edit of parameters, not a value that can be replayed on its own: sending
// the data-entry byte without its parameter number would write the wrong parameter. Tracktion
// replays the complete sequence for the clip that is playing, so nothing is lost there.
inline bool isExcludedController (int number) noexcept
{
    return number == 6 || number == 38 || (number >= 96 && number <= 101);
}

// Message thread only: reads the clip sequences. Muted clips contribute nothing, and MPE-mode clips
// are left to Tracktion's own expression reconstruction.
inline std::shared_ptr<const Snapshot> build (const std::vector<te::MidiClip*>& clips)
{
    auto snapshot = std::make_shared<Snapshot>();
    for (auto* clip : clips)
    {
        if (clip == nullptr || clip->isMuted() || clip->getMPEMode()) continue;
        const auto position = clip->getPosition().time;
        const int index = static_cast<int> (snapshot->clips.size());
        const ClipRange range { position.getStart().inSeconds(), position.getEnd().inSeconds() };
        snapshot->clips.push_back (range);
        auto& sequence = clip->getSequence();
        const int channel = sequence.getMidiChannel().getChannelNumber();
        for (auto* note : sequence.getNotes())
        {
            if (note == nullptr) continue;
            const auto start = note->getEditStartTime (*clip).inSeconds();
            const auto end = note->getEditEndTime (*clip).inSeconds();
            if (start < range.start - 1.0e-9 || start >= range.end) continue;
            snapshot->notes.push_back ({ start, end, channel, note->getNoteNumber() });
        }
        for (auto* controller : sequence.getControllerEvents())
        {
            if (controller == nullptr) continue;
            const int type = controller->getType();
            const int value = controller->getControllerValue();
            Event event;
            event.clip = index;
            event.channel = channel;
            if (type >= 0 && type < 128)
            {
                if (isExcludedController (type)) continue;
                event.kind = Kind::controller;
                event.number = type;
                // MidiControllerEvent keeps every 7-bit value scaled by 128; playback sends value >> 7.
                event.value = value >> 7;
            }
            else if (type == te::MidiControllerEvent::pitchWheelType)
            {
                event.kind = Kind::pitchBend;
                event.value = value;
            }
            else if (type == te::MidiControllerEvent::channelPressureType)
            {
                event.kind = Kind::channelPressure;
                event.value = value >> 7;
            }
            else if (type == te::MidiControllerEvent::aftertouchType)
            {
                event.kind = Kind::polyAftertouch;
                event.number = controller->getMetadata();
                event.value = value >> 7;
            }
            else
            {
                // Program/bank are out of scope by decision; SysEx cannot be replayed as state.
                continue;
            }
            event.time = controller->getEditTime (*clip).inSeconds();
            if (event.time < range.start - 1.0e-9 || event.time >= range.end) continue;
            if (event.channel < 1 || event.channel > 16) continue;
            if (event.number < 0 || event.number > 127) continue;
            snapshot->events.push_back (event);
        }
        // D28: the values a ramp passes through are state too, so a locate inside a curve resumes on it.
        controller::forEachRamp (sequence, 0.0, [&] (int type, double beat, int value)
        {
            Event event;
            event.clip = index;
            event.channel = channel;
            event.value = value;
            if (controller::isPitchBend (type)) event.kind = Kind::pitchBend;
            else if (type == controller::channelPressureType) event.kind = Kind::channelPressure;
            else { event.kind = Kind::controller; event.number = type; }
            event.time = clip->edit.tempoSequence.toTime (controller::editBeatOf (*clip, beat)).inSeconds();
            if (event.time < range.start - 1.0e-9 || event.time >= range.end || event.channel < 1 || event.channel > 16) return;
            snapshot->events.push_back (event);
        });
    }
    std::stable_sort (snapshot->events.begin(), snapshot->events.end(),
                      [] (const Event& a, const Event& b) { return a.time < b.time; });
    return snapshot;
}

inline juce::MidiMessage messageFor (const Event& event)
{
    const auto value = juce::jlimit (0, 127, event.value);
    switch (event.kind)
    {
        case Kind::pitchBend:       return juce::MidiMessage::pitchWheel (event.channel, juce::jlimit (0, 16383, event.value));
        case Kind::channelPressure: return juce::MidiMessage::channelPressureChange (event.channel, value);
        case Kind::polyAftertouch:  return juce::MidiMessage::aftertouchChange (event.channel, event.number, value);
        case Kind::controller:
        default:                    return juce::MidiMessage::controllerEvent (event.channel, event.number, value);
    }
}

// The most messages a single locate can add: 16 channels x (128 controllers + bend + pressure) is
// already above any real state set, and poly aftertouch is bounded by the held notes.
inline constexpr int maximumChaseMessages = 2048;

// Audio thread: emits the last value of every state key at `time`. Keys whose last event belongs to
// the clip that contains `time` are skipped for controllers and pitch bend, because Tracktion sends
// them from the playing clip itself.
template <typename Emit>
inline void resolve (const Snapshot& snapshot, double time, Emit&& emit)
{
    if (snapshot.events.empty()) return;
    const int currentClip = snapshot.clipAt (time);
    std::array<juce::uint64, 32> held {};        // 16 channels x 128 pitches
    for (const auto& note : snapshot.notes)
        if (note.channel >= 1 && note.channel <= 16 && note.pitch >= 0 && note.pitch < 128
            && note.start <= time && note.end > time)
            held[(size_t) (note.channel - 1) * 2 + (size_t) (note.pitch >> 6)] |= (juce::uint64) 1 << (note.pitch & 63);

    std::array<juce::uint64, 128> emitted {};     // 16 channels x 4 kinds x 128 numbers
    int sent = 0;
    for (size_t index = snapshot.events.size(); index-- > 0 && sent < maximumChaseMessages;)
    {
        const auto& event = snapshot.events[index];
        if (event.time > time + 1.0e-9) continue;
        if (event.channel < 1 || event.channel > 16 || event.number < 0 || event.number >= 128) continue;
        const size_t bit = (size_t) ((event.channel - 1) * 4 + static_cast<int> (event.kind)) * 128 + (size_t) event.number;
        const auto mask = (juce::uint64) 1 << (bit & 63);
        auto& word = emitted[bit >> 6];
        if ((word & mask) != 0) continue;
        word |= mask;
        if (event.kind == Kind::polyAftertouch
            && (held[(size_t) (event.channel - 1) * 2 + (size_t) (event.number >> 6)]
                & ((juce::uint64) 1 << (event.number & 63))) == 0)
            continue;
        if (event.clip == currentClip && (event.kind == Kind::controller || event.kind == Kind::pitchBend)) continue;
        emit (event);
        ++sent;
    }
}

// The handoff to the audio thread (Source/SnapshotHandoff.h): one slot per track.
using Slot = handoff::Slot<Snapshot>;
using Registry = handoff::Registry<Snapshot>;
using handoff::acquire;
using handoff::release;
}
