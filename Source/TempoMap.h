#pragma once
#include "Conductor.h"
#include <algorithm>

namespace composer::tempo
{
// D42: editing a whole tempo map as pure arithmetic over Tracktion's points (curve 0 ramps, 1 holds).
// Every result keeps the first point at beat 0, beats strictly increasing and BPM inside 20–300.
using Point = conductor::Point;
inline constexpr double minBpm = 20, maxBpm = 300;

inline double clampBpm(double bpm) { return std::round(std::clamp(bpm, minBpm, maxBpm) * 100.0) / 100.0; }

// Sorted by beat; on a shared beat the later entry wins, so callers append what should replace.
inline std::vector<Point> sorted(std::vector<Point> map)
{
    std::stable_sort(map.begin(), map.end(), [](const Point& a, const Point& b) { return a.beat < b.beat; });
    std::vector<Point> result;
    for (const auto& p : map)
        if (!result.empty() && std::abs(result.back().beat - p.beat) < 1.0e-9) result.back() = p;
        else result.push_back(p);
    return result;
}
inline std::vector<Point> normalise(std::vector<Point> map)
{
    auto result = sorted(std::move(map));
    if (!result.empty()) result.front().beat = 0;
    return result;
}

inline bool isSelected(const std::vector<double>& beats, double beat)
{
    return std::any_of(beats.begin(), beats.end(), [beat](double b) { return std::abs(b - beat) < 1.0e-9; });
}

// A new point takes the curve of the segment it splits, so a ramp stays a ramp.
inline std::vector<Point> insert(std::vector<Point> map, double beat, double bpm)
{
    float curve = 1.0f;
    for (const auto& p : map)
        if (p.beat <= beat) curve = p.curve;
    map.push_back({ std::max(0.0, beat), clampBpm(bpm), curve });
    return normalise(std::move(map));
}

// The first point is never removed.
inline std::vector<Point> remove(const std::vector<Point>& map, const std::vector<double>& beats)
{
    std::vector<Point> result;
    for (size_t i = 0; i < map.size(); ++i)
        if (i == 0 || !isSelected(beats, map[i].beat)) result.push_back(map[i]);
    return result;
}

// Any step among the selection makes them all ramps; otherwise they all become steps.
inline std::vector<Point> toggleRamp(std::vector<Point> map, const std::vector<double>& beats)
{
    bool anyStep = false;
    for (const auto& p : map) anyStep |= isSelected(beats, p.beat) && p.curve != 0;
    for (auto& p : map)
        if (isSelected(beats, p.beat)) p.curve = anyStep ? 0.0f : 1.0f;
    return map;
}

struct Moved
{
    std::vector<Point> map;
    std::vector<double> selection;
};

// The selection moves together; the first point keeps beat 0 and the others stay at or after
// `minimumBeat`. A moved point that lands on an unmoved one replaces it.
inline Moved move(const std::vector<Point>& map, const std::vector<double>& beats, double deltaBeat,
                  double deltaBpm, double minimumBeat)
{
    Moved result;
    std::vector<Point> moved;
    for (size_t i = 0; i < map.size(); ++i)
    {
        auto p = map[i];
        if (!isSelected(beats, p.beat)) { result.map.push_back(p); continue; }
        p.beat = i == 0 ? 0.0 : std::max(minimumBeat, p.beat + deltaBeat);
        p.bpm = clampBpm(p.bpm + deltaBpm);
        moved.push_back(p);
        result.selection.push_back(p.beat);
    }
    result.map.insert(result.map.end(), moved.begin(), moved.end());
    result.map = normalise(std::move(result.map));
    return result;
}

// A freehand or line stroke: its points replace every point in its beat range, ramp to each other,
// and the last one holds until the next original point.
inline std::vector<Point> replaceRange(const std::vector<Point>& map, std::vector<Point> drawn)
{
    drawn = sorted(std::move(drawn));
    if (drawn.empty()) return map;
    const auto from = drawn.front().beat, to = drawn.back().beat;
    std::vector<Point> result;
    for (const auto& p : map)
        if (p.beat < from - 1.0e-9 || p.beat > to + 1.0e-9) result.push_back(p);
    for (size_t i = 0; i < drawn.size(); ++i)
        result.push_back({ std::max(0.0, drawn[i].beat), clampBpm(drawn[i].bpm), i + 1 < drawn.size() ? 0.0f : 1.0f });
    return normalise(std::move(result));
}

struct Range
{
    double low = 100, high = 140;
};

// The project's min/max with a margin of a tenth of the span, at least 5 BPM, inside 20–300.
inline Range scale(const std::vector<Point>& map)
{
    if (map.empty()) return {};
    auto [low, high] = std::minmax_element(map.begin(), map.end(), [](const Point& a, const Point& b) { return a.bpm < b.bpm; });
    const auto margin = std::max(5.0, (high->bpm - low->bpm) * 0.1);
    return { std::max(minBpm, low->bpm - margin), std::min(maxBpm, high->bpm + margin) };
}
}
