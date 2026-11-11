#pragma once

namespace tracktion::inline engine
{
// Build-local extension of the native MPE remapper: a key-up must not discard
// the actual destination member channel while sustain/sostenuto still holds it.
struct ComposerMpeOwnership
{
    uint64_t keys[17][2] {};
    unsigned pedals[17] {};
    void clear(int channel) noexcept { keys[channel][0] = keys[channel][1] = 0; pedals[channel] = 0; }
    void reset() noexcept { for (int channel = 0; channel <= 16; ++channel) clear(channel); }
    void observe(int channel, const juce::MidiMessage& message) noexcept
    {
        if (message.isNoteOnOrOff())
        {
            const int pitch = message.getNoteNumber();
            const uint64_t bit = uint64_t(1) << (pitch % 64);
            if (message.isNoteOn()) keys[channel][pitch / 64] |= bit;
            else keys[channel][pitch / 64] &= ~bit;
        }
        else if (message.isController())
        {
            const int cc = message.getControllerNumber();
            if (cc == 64 || cc == 66)
            {
                const unsigned bit = cc == 64 ? 1u : 2u;
                if (message.getControllerValue() >= 64) pedals[channel] |= bit;
                else pedals[channel] &= ~bit;
            }
        }
        if (message.isAllNotesOff() || message.isResetAllControllers()) clear(channel);
    }
    bool mayRelease(int channel, const juce::MidiMessage& message) const noexcept
    {
        if (message.isAllNotesOff() || message.isResetAllControllers()) return true;
        const bool cleanup = message.isNoteOff() || (message.isController()
            && (message.getControllerNumber() == 64 || message.getControllerNumber() == 66)
            && message.getControllerValue() < 64);
        return cleanup && keys[channel][0] == 0 && keys[channel][1] == 0 && pedals[channel] == 0;
    }
};
}
