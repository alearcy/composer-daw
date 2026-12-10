#pragma once
#include <tracktion_engine/tracktion_engine.h>
#include "ScoreDynamics.h"
#include <algorithm>
#include <optional>
#include <vector>

// D66 MIDI takes. A part with takes keeps what plays (the comp) in its own sequence, like any part, and
// parks under COMPOSER_TAKES the material of each take that the comp does not play. The take a playing
// event belongs to follows from the comp: the take whose section holds its beat (a note's attack). So an
// edit in the sequence edits the take that plays there, and re-comping only moves events between the
// sequence and the parks. Every position is in sequence beats, as the notes' own.
namespace composer::takes
{
namespace te = tracktion;

enum class Mode { merge, replace, newTake };
inline const juce::Identifier rootID { "COMPOSER_TAKES" }, sectionID { "SECTION" }, takeID { "TAKE" },
    beatID { "b" }, indexID { "t" },
    // Saved on the edit (global, default Merge) and on a track (absent = follow the global mode).
    modeID { "composerRecordMode" },
    // View state on the track: its take lanes are open.
    lanesID { "composerTakeLanes" },
    // Track child holding each lane's name and height by take index (absent = "Take n", 40 px).
    laneListID { "COMPOSER_TAKE_LANES" }, laneID { "LANE" }, laneNameID { "name" }, laneHeightID { "height" };

inline juce::String toString(Mode mode) { return mode == Mode::replace ? "replace" : mode == Mode::newTake ? "newTake" : "merge"; }
inline std::optional<Mode> parse(const juce::String& text)
{
    if (text == "merge") return Mode::merge;
    if (text == "replace") return Mode::replace;
    if (text == "newTake") return Mode::newTake;
    return std::nullopt;
}
inline juce::String name(Mode mode) { return mode == Mode::replace ? "Replace" : mode == Mode::newTake ? "New take" : "Merge"; }

// The comp is a step function: each section plays its take from its start to the next section. The first
// section reaches back without limit; it is stored at `origin`.
struct Section
{
    double start = 0;
    int take = 0;
    bool operator==(const Section&) const = default;
};
using Comp = std::vector<Section>;
inline constexpr double origin = -1.0e9, epsilon = 1.0e-9;

inline int at(const Comp& comp, double beat)
{
    int take = comp.empty() ? 0 : comp.front().take;
    for (const auto& section : comp)
    {
        if (section.start > beat + epsilon) break;
        take = section.take;
    }
    return take;
}
// Sorted, the first at origin, a later section at the same start replacing an earlier one, no repeats.
inline Comp normalised(Comp comp)
{
    if (comp.empty()) return { { origin, 0 } };
    std::stable_sort(comp.begin(), comp.end(), [](const Section& a, const Section& b) { return a.start < b.start; });
    Comp unique;
    for (const auto& section : comp)
    {
        if (!unique.empty() && std::abs(unique.back().start - section.start) <= epsilon) unique.back() = section;
        else unique.push_back(section);
    }
    unique.front().start = origin;
    Comp result;
    for (const auto& section : unique)
        if (result.empty() || result.back().take != section.take) result.push_back(section);
    return result;
}
// `take` plays over [from, to); the rest is unchanged.
inline Comp with(const Comp& comp, double from, double to, int take)
{
    if (!(to > from + epsilon)) return normalised(comp);
    Comp result;
    for (const auto& section : comp) if (section.start < from - epsilon) result.push_back(section);
    result.push_back({ from, take });
    result.push_back({ to, at(comp, to) });
    for (const auto& section : comp) if (section.start > to + epsilon) result.push_back(section);
    return normalised(result);
}
// The beat ranges [start, end) where take plays, clipped to [from, to).
inline std::vector<std::pair<double, double>> ranges(const Comp& comp, int take, double from, double to)
{
    std::vector<std::pair<double, double>> result;
    for (size_t i = 0; i < comp.size(); ++i)
    {
        if (comp[i].take != take) continue;
        const double start = std::max(from, comp[i].start), end = std::min(to, i + 1 < comp.size() ? comp[i + 1].start : to);
        if (end > start + epsilon) result.emplace_back(start, end);
    }
    return result;
}

// ---- The part's state ----------------------------------------------------------------------------
inline juce::ValueTree root(const juce::ValueTree& clip) { return clip.getChildWithName(rootID); }
inline int count(const juce::ValueTree& clip)
{
    int n = 0;
    for (const auto& child : root(clip)) if (child.hasType(takeID)) ++n;
    return n;
}
inline juce::ValueTree park(const juce::ValueTree& clip, int take)
{
    int n = 0;
    for (const auto& child : root(clip))
        if (child.hasType(takeID) && n++ == take) return child;
    return {};
}
inline Comp comp(const juce::ValueTree& clip)
{
    Comp result;
    for (const auto& child : root(clip))
        if (child.hasType(sectionID)) result.push_back({ static_cast<double>(child[beatID]), static_cast<int>(child[indexID]) });
    return normalised(result);
}
inline bool isEvent(const juce::ValueTree& e) { return e.hasType(te::IDs::NOTE) || e.hasType(te::IDs::CONTROL); }
inline double beatOf(const juce::ValueTree& e) { return static_cast<double>(e[te::IDs::b]); }

inline void writeComp(juce::ValueTree clip, const Comp& next, juce::UndoManager* um)
{
    auto r = root(clip);
    for (int i = r.getNumChildren(); --i >= 0;)
        if (r.getChild(i).hasType(sectionID)) r.removeChild(i, um);
    for (const auto& section : normalised(next))
        r.appendChild(juce::ValueTree(sectionID, { { beatID, section.start }, { indexID, section.take } }), um);
}
// A part without takes gets take 0 (all it holds) playing everywhere.
inline void ensureRoot(te::MidiClip& clip, juce::UndoManager* um)
{
    if (root(clip.state).isValid()) return;
    juce::ValueTree r(rootID);
    r.appendChild(juce::ValueTree(takeID), nullptr);
    r.appendChild(juce::ValueTree(sectionID, { { beatID, origin }, { indexID, 0 } }), nullptr);
    clip.state.appendChild(r, um);
}

// Moves events between the sequence and the parks so the sequence plays `next`.
inline void recomp(te::MidiClip& clip, const Comp& next, juce::UndoManager* um)
{
    if (!root(clip.state).isValid()) return;
    const auto previous = comp(clip.state);
    const auto target = normalised(next);
    auto sequence = clip.getSequence().state;
    const int takes = count(clip.state);
    std::vector<std::pair<juce::ValueTree, int>> leaving;
    std::vector<juce::ValueTree> arriving;
    for (const auto& e : sequence)
        if (isEvent(e))
            if (const int take = at(previous, beatOf(e)); at(target, beatOf(e)) != take && take < takes) leaving.emplace_back(e, take);
    for (int take = 0; take < takes; ++take)
        for (const auto& e : park(clip.state, take))
            if (at(target, beatOf(e)) == take) arriving.push_back(e);
    for (auto& [e, take] : leaving)
    {
        sequence.removeChild(e, um);
        park(clip.state, take).appendChild(e, um);
    }
    for (auto& e : arriving)
    {
        e.getParent().removeChild(e, um);
        sequence.appendChild(e, um);
    }
    writeComp(clip.state, target, um);
}

// Copies of the events of a take, with whether the comp plays them.
struct Event
{
    juce::ValueTree tree;
    bool playing = false;
};
inline std::vector<Event> eventsOf(te::MidiClip& clip, int take)
{
    std::vector<Event> result;
    const auto current = comp(clip.state);
    const bool any = root(clip.state).isValid();
    for (const auto& e : clip.getSequence().state)
        if (isEvent(e) && (!any || at(current, beatOf(e)) == take)) result.push_back({ e, true });
    for (const auto& e : park(clip.state, take)) result.push_back({ e, false });
    return result;
}

// Adds a take made of `events` (detached trees in sequence beats) and plays it over [from, to).
inline void addTake(te::MidiClip& clip, std::vector<juce::ValueTree> events, double from, double to, juce::UndoManager* um)
{
    ensureRoot(clip, um);
    juce::ValueTree take(takeID);
    for (auto& e : events) take.appendChild(e, nullptr);
    root(clip.state).appendChild(take, um);
    recomp(clip, with(comp(clip.state), from, to, count(clip.state) - 1), um);
}
inline void flatten(te::MidiClip& clip, juce::UndoManager* um)
{
    if (auto r = root(clip.state); r.isValid()) clip.state.removeChild(r, um);
}
// Its sections pass to the previous take (the next for take 0); one take left is a normal part.
inline void remove(te::MidiClip& clip, int take, juce::UndoManager* um)
{
    const int takes = count(clip.state);
    if (takes < 2 || take < 0 || take >= takes) return;
    const int heir = take > 0 ? take - 1 : 1;
    auto next = comp(clip.state);
    for (auto& section : next) if (section.take == take) section.take = heir;
    recomp(clip, next, um);
    root(clip.state).removeChild(park(clip.state, take), um);
    if (takes == 2) { flatten(clip, um); return; }
    next = comp(clip.state);
    for (auto& section : next) if (section.take > take) --section.take;
    writeComp(clip.state, next, um);
}
// Section boundaries and parked events follow a shift of the part's notes.
inline void shift(juce::ValueTree clip, double delta, juce::UndoManager* um)
{
    if (std::abs(delta) <= epsilon) return;
    dynamics::move(clip, delta, 1.0, um); // D86: notation dynamics keep their place too
    for (auto child : root(clip))
    {
        if (child.hasType(sectionID) && static_cast<double>(child[beatID]) > origin + 1.0)
            child.setProperty(beatID, static_cast<double>(child[beatID]) + delta, um);
        if (child.hasType(takeID))
            for (auto e : child) e.setProperty(te::IDs::b, beatOf(e) + delta, um);
    }
}
// D71: section boundaries and parked events follow a stretch of the part's notes (beats times factor); a
// parked note never becomes shorter than `shortest`.
inline void scale(juce::ValueTree clip, double factor, double shortest, juce::UndoManager* um)
{
    if (std::abs(factor - 1.0) <= epsilon) return;
    dynamics::move(clip, 0.0, factor, um);
    for (auto child : root(clip))
    {
        if (child.hasType(sectionID) && static_cast<double>(child[beatID]) > origin + 1.0)
            child.setProperty(beatID, static_cast<double>(child[beatID]) * factor, um);
        if (child.hasType(takeID))
            for (auto e : child)
            {
                e.setProperty(te::IDs::b, beatOf(e) * factor, um);
                if (e.hasType(te::IDs::NOTE))
                    e.setProperty(te::IDs::l, std::max(shortest, static_cast<double>(e[te::IDs::l]) * factor), um);
            }
    }
}
// A piece of a split part keeps only the parked events that start inside it.
inline void keepWithin(juce::ValueTree clip, double from, double to, juce::UndoManager* um)
{
    for (auto child : root(clip))
        if (child.hasType(takeID))
            for (int i = child.getNumChildren(); --i >= 0;)
                if (const auto b = beatOf(child.getChild(i)); b < from - epsilon || b >= to - epsilon) child.removeChild(i, um);
}
}
