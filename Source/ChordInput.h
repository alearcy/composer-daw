#pragma once
#include "ProjectSession.h"

namespace composer
{
// D06: the chord heard on every physical MIDI input. Defined here so the session's destructor and
// the chord sources share one complete type.
struct ProjectSession::ChordInput : tracktion::PhysicalMidiInputDevice::Listener
{
    // MIDI thread writes, message thread reads: counters and flags only, no allocation, no locking.
    std::array<std::atomic<int>, 128> held {};
    std::array<std::atomic<bool>, 128> sustained {};
    std::atomic<bool> pedal { false };
    void handleIncomingMidiMessage(const juce::MidiMessage& message) override
    {
        if (message.isNoteOn())
        {
            const auto pitch = message.getNoteNumber();
            if (pitch >= 0 && pitch < 128) { held[(size_t) pitch].fetch_add(1); sustained[(size_t) pitch].store(false); }
        }
        else if (message.isNoteOff())
        {
            const auto pitch = message.getNoteNumber();
            if (pitch < 0 || pitch >= 128) return;
            if (held[(size_t) pitch].load() > 0) held[(size_t) pitch].fetch_sub(1);
            if (pedal.load()) sustained[(size_t) pitch].store(true);
        }
        else if (message.isSustainPedalOn()) pedal.store(true);
        else if (message.isSustainPedalOff())
        {
            pedal.store(false);
            for (auto& flag : sustained) flag.store(false);
        }
        else if (message.isAllNotesOff() || message.isAllSoundOff()) clear();
    }
    void clear()
    {
        for (auto& count : held) count.store(0);
        for (auto& flag : sustained) flag.store(false);
        pedal.store(false);
    }
};
}
