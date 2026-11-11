#pragma once
#include <juce_audio_basics/juce_audio_basics.h>
#include <algorithm>
#include <cmath>
#include <optional>
#include <vector>

namespace composer::tap
{
// D40: tap tempo as pure arithmetic. Times are seconds on one monotonic clock; the session owns
// where they come from (key, click or the MIDI message's own timestamp).
inline constexpr double resetSeconds = 3.0;
inline constexpr size_t averagedIntervals = 4;
inline constexpr double minimumBpm = 20, maximumBpm = 300;

struct Sequence
{
    std::vector<double> times;

    // A pause longer than resetSeconds (or a clock going backwards) starts a new sequence.
    void add(double seconds)
    {
        if (!times.empty() && (!(seconds > times.back()) || seconds - times.back() > resetSeconds)) times.clear();
        times.push_back(seconds);
        if (times.size() > averagedIntervals + 1) times.erase(times.begin());
    }
    void reset() { times.clear(); }
    int taps() const { return static_cast<int>(times.size()); }

    // Quarter-note BPM when one tap is one beat of `denominator`; empty before the second tap.
    std::optional<double> bpm(int denominator) const
    {
        if (times.size() < 2 || denominator <= 0) return std::nullopt;
        const auto interval = (times.back() - times.front()) / static_cast<double>(times.size() - 1);
        const auto quarters = 60.0 / interval * 4.0 / denominator;
        return std::round(std::clamp(quarters, minimumBpm, maximumBpm) * 100.0) / 100.0;
    }
};

// A learned MIDI trigger: one note or one CC on one channel of one input device.
struct Trigger
{
    juce::String device;
    int channel = 1, number = 0;
    bool controller = false;
    bool operator==(const Trigger&) const = default;

    bool matches(const juce::MidiMessage& m) const
    {
        if (m.getChannel() != channel) return false;
        return controller ? m.isController() && m.getControllerNumber() == number
                          : (m.isNoteOnOrOff() && m.getNoteNumber() == number);
    }
    juce::String describe() const
    {
        return device + ", ch " + juce::String(channel) + ", "
            + (controller ? "CC " + juce::String(number)
                          : juce::MidiMessage::getMidiNoteName(number, true, true, 3));
    }
    juce::String toString() const
    {
        return juce::StringArray { device, juce::String(channel), juce::String(number), controller ? "cc" : "note" }
            .joinIntoString("\n");
    }
    static std::optional<Trigger> fromString(const juce::String& text)
    {
        const auto parts = juce::StringArray::fromLines(text);
        if (parts.size() != 4 || parts[0].isEmpty()) return std::nullopt;
        Trigger t { parts[0], parts[1].getIntValue(), parts[2].getIntValue(), parts[3] == "cc" };
        if (t.channel < 1 || t.channel > 16 || t.number < 0 || t.number > 127) return std::nullopt;
        return t;
    }
};
}
