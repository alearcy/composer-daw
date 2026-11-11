#pragma once

#include <juce_data_structures/juce_data_structures.h>
#include <vector>

namespace composer
{
using Tick = juce::int64;
inline constexpr Tick ticksPerQuarter = 960;

struct Note
{
    juce::String id = juce::Uuid().toString();
    Tick start = 0;
    Tick duration = ticksPerQuarter;
    int pitch = 60;
    int velocity = 80;
    int channel = 1;

    bool operator==(const Note&) const = default;
};

// Editor-thread state. Playback must use a separate immutable snapshot.
class MidiClip
{
public:
    explicit MidiClip(Tick length = 16 * ticksPerQuarter);

    Tick length() const { return lengthTicks; }
    std::vector<Note> notes() const;
    juce::Result addNotes(const std::vector<Note>&);
    juce::Result replaceNotes(const std::vector<Note>&);
    juce::Result removeNotes(const std::vector<juce::String>& ids);
    bool undo();
    bool redo();

    // Nearest grid point; exact ties round forward. Negative positions clamp to zero.
    static Tick snap(Tick position, Tick grid);

private:
    juce::Result validate(const Note&) const;
    juce::ValueTree find(const juce::String&) const;
    static void write(juce::ValueTree, const Note&, juce::UndoManager*);

    const Tick lengthTicks;
    juce::ValueTree state { "MidiClip" };
    juce::UndoManager history;
};
}
