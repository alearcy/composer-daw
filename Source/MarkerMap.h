#pragma once
#include <juce_graphics/juce_graphics.h>
#include <algorithm>
#include <optional>
#include <vector>

namespace composer::marker
{
// D45: markers as plain values, so the lanes, the piano roll, the list and the navigation commands
// share one ordering and one id rule. Positions are project beats; a point marker has end == start.
struct Marker
{
    int id = 0;
    juce::String name, lane;
    juce::Colour colour;
    double start = 0, end = 0;
    bool range = false, locked = false;
    bool operator==(const Marker&) const = default;
};

// A lane without a colour of its own (transparent) takes the kit's track hue of its position; a
// marker with a transparent colour takes its lane's.
struct Lane
{
    juce::String id, name;
    juce::Colour colour;
    bool operator==(const Lane&) const = default;
};

inline constexpr int minimumHeight = 40, maximumHeight = 240, defaultHeight = 40, collapsedHeight = 20;

// The first positive id no marker uses: ids are stable and never renumbered.
inline int firstFreeId(const std::vector<Marker>& markers)
{
    for (int id = 1;; ++id)
        if (std::none_of(markers.begin(), markers.end(), [id](const Marker& m) { return m.id == id; })) return id;
}

// Time order across every lane; a range counts by its start, ties by id.
inline std::vector<Marker> sorted(std::vector<Marker> markers)
{
    std::stable_sort(markers.begin(), markers.end(), [](const Marker& a, const Marker& b)
    { return a.start != b.start ? a.start < b.start : a.id < b.id; });
    return markers;
}

inline constexpr double epsilon = 1.0e-6;

inline std::optional<Marker> previous(const std::vector<Marker>& markers, double beat)
{
    std::optional<Marker> found;
    for (const auto& m : sorted(markers))
        if (m.start < beat - epsilon) found = m;
    return found;
}

inline std::optional<Marker> next(const std::vector<Marker>& markers, double beat)
{
    for (const auto& m : sorted(markers))
        if (m.start > beat + epsilon) return m;
    return {};
}

// "Go to marker…": an id when the text is a number, otherwise the first marker in time whose name
// contains the text, ignoring case.
inline std::optional<Marker> find(const std::vector<Marker>& markers, const juce::String& query)
{
    const auto text = query.trim();
    if (text.isEmpty()) return {};
    const bool number = text.containsOnly("0123456789");
    for (const auto& m : sorted(markers))
        if (number ? m.id == text.getIntValue() : m.name.containsIgnoreCase(text)) return m;
    return {};
}
}
