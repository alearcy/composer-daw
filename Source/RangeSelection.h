#pragma once
#include <juce_data_structures/juce_data_structures.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <optional>
#include <utility>
#include <vector>

namespace composer::range
{
// D112: one range over a run of contiguous tracks, in project beats. A cursor is a range of zero length.
struct Selection
{
    std::vector<juce::ValueTree> tracks; // in the order the arrangement shows them
    double start = 0, end = 0;
    double length() const { return end - start; }
    bool cursor() const { return length() < 1.0e-6; }
    bool operator==(const Selection&) const = default;
};

// What Tab looks for in audio. Without audio under the cursor both go to note starts, note ends and part edges.
enum class Target { zeroCrossing, transient };

// Removes [at, at + length) from a track's time, or inserts `length` beats at `at`.
inline constexpr double epsilon = 1.0e-6;
struct TimeEdit
{
    double at = 0, length = 0;
    bool insert = false;
    double end() const { return at + length; }
};

// Automation follows the content; boundary points keep the shape on both sides of the edit.
struct CurvePoint
{
    double beat = 0;
    float value = 0, bend = 0;
    bool operator==(const CurvePoint&) const = default;
};
inline std::vector<CurvePoint> curve(const std::vector<CurvePoint>& points, const std::function<float(double)>& valueAt, const TimeEdit& t)
{
    const auto last = t.insert ? t.at : t.end();
    std::vector<CurvePoint> before, inside, after;
    for (const auto& p : points)
        (p.beat < t.at - epsilon ? before : p.beat > last + epsilon ? after : inside).push_back(p);
    const bool boundaries = !inside.empty() || (!before.empty() && !after.empty());
    // At a step on an edge the first point is what plays up to it, the last what plays from it.
    const auto edge = [&](double beat, bool first)
    {
        std::optional<float> found;
        for (const auto& p : inside)
            if (std::abs(p.beat - beat) < epsilon && !(first && found)) found = p.value;
        return found ? *found : valueAt(beat);
    };
    auto result = before;
    if (t.insert)
    {
        if (boundaries)
        {
            const auto value = edge(t.at, true);
            result.push_back({ t.at, value, 0.0f });
            if (inside.empty()) result.push_back({ t.end(), value, 0.0f }); // otherwise the shifted point ends the hold
        }
        for (auto p : inside) { p.beat += t.length; result.push_back(p); }
    }
    else if (boundaries)
    {
        const auto left = edge(t.at, true), right = edge(t.end(), false);
        if (!before.empty()) result.push_back({ t.at, left, 0.0f });
        if (before.empty() || std::abs(left - right) > 1.0e-6f) result.push_back({ t.at, right, 0.0f });
    }
    for (auto p : after) { p.beat += t.insert ? t.length : -t.length; result.push_back(p); }
    return result;
}
}
