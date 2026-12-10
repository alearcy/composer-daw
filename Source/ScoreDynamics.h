#pragma once
// D86: the notation dynamics of a MIDI part. They are written in the score and never change the sound. Beats are
// part-local, like the notes'; takes::shift and takes::scale move them whenever a part's content moves.
#include <juce_data_structures/juce_data_structures.h>
#include <algorithm>
#include <cmath>
#include <vector>

namespace composer::dynamics
{
struct Mark
{
    double beat = 0, length = 0; // length 0: a dynamic mark; otherwise a hairpin.
    int value = 4;               // A mark's level, ppp (0) to fff (7); a hairpin's 0 crescendo, 1 diminuendo.
    bool hairpin() const { return length > 0; }
    bool operator==(const Mark&) const = default;
};
inline constexpr int levels = 8;
inline const char* const names[levels] { "ppp", "pp", "p", "mp", "mf", "f", "ff", "fff" };

inline const juce::Identifier listID("SCOREDYNAMICS"), markID("MARK"), beatID("b"), lengthID("len"), valueID("v");

inline bool isValid(const Mark& m)
{
    return std::isfinite(m.beat) && std::isfinite(m.length) && m.length >= 0 && m.value >= 0 && m.value < (m.hairpin() ? 2 : levels);
}

inline std::vector<Mark> read(const juce::ValueTree& part)
{
    std::vector<Mark> result;
    for (const auto child : part.getChildWithName(listID))
    {
        const Mark mark { child[beatID], child[lengthID], child[valueID] };
        if (isValid(mark)) result.push_back(mark);
    }
    std::stable_sort(result.begin(), result.end(), [](const Mark& a, const Mark& b) { return a.beat < b.beat; });
    return result;
}

inline void write(juce::ValueTree part, const std::vector<Mark>& marks, juce::UndoManager* um)
{
    auto list = part.getOrCreateChildWithName(listID, um);
    list.removeAllChildren(um);
    for (const auto& mark : marks)
    {
        juce::ValueTree child(markID);
        child.setProperty(beatID, mark.beat, nullptr);
        child.setProperty(lengthID, mark.length, nullptr);
        child.setProperty(valueID, mark.value, nullptr);
        list.appendChild(child, um);
    }
}

inline void move(juce::ValueTree part, double delta, double factor, juce::UndoManager* um)
{
    for (auto child : part.getChildWithName(listID))
    {
        child.setProperty(beatID, static_cast<double>(child[beatID]) * factor + delta, um);
        child.setProperty(lengthID, static_cast<double>(child[lengthID]) * factor, um);
    }
}
}
