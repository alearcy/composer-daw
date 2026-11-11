#pragma once
#include <cmath>
#include <optional>
#include <vector>

namespace composer::conductor
{
// D41: the tempo map a conducting pass produces, as pure arithmetic over Tracktion's tempo points.
// Curve follows Tracktion: 0 ramps linearly to the next point, ±1 holds (step).
struct Point
{
    double beat = 0, bpm = 120;
    float curve = 1.0f;
    bool operator==(const Point&) const = default;
};

// Tempo of a sorted map (first point at beat 0) at `beat`.
// shortcut: bezier curves (0 < |curve| < 1) read as steps; exact once D42 draws curved tempo.
inline double bpmAt(const std::vector<Point>& map, double beat)
{
    for (size_t i = map.size(); i-- > 0;)
        if (map[i].beat <= beat)
        {
            if (map[i].curve != 0 || i + 1 == map.size()) return map[i].bpm;
            const auto& next = map[i + 1];
            return map[i].bpm + (next.bpm - map[i].bpm) * (beat - map[i].beat) / (next.beat - map[i].beat);
        }
    return map.empty() ? 120 : map.front().bpm;
}

// A tap that rounds onto (or before) the last tapped beat updates it instead of adding a point.
inline void addTap(std::vector<Point>& taps, double beat, double bpm)
{
    if (!taps.empty() && beat <= taps.back().beat) taps.back().bpm = bpm;
    else taps.push_back({ beat, bpm });
}

// The map with `taps` punched in: originals before the first tap, the taps as ramps, then either the
// last tap held (open pass, no `end`) or the original tempo restored from `end` on.
inline std::vector<Point> punch(const std::vector<Point>& original, const std::vector<Point>& taps,
                                std::optional<double> end)
{
    if (taps.empty()) return original;
    std::vector<Point> map;
    for (const auto& p : original)
        if (p.beat < taps.front().beat) map.push_back(p);
    for (size_t i = 0; i < taps.size(); ++i)
        map.push_back({ taps[i].beat, taps[i].bpm, i + 1 < taps.size() ? 0.0f : 1.0f });
    if (!end) return map;
    const Point* containing = nullptr;
    for (const auto& p : original)
        if (p.beat <= *end) containing = &p;
    if (containing == nullptr || containing->beat < *end)
        map.push_back({ *end, bpmAt(original, *end), containing ? containing->curve : 1.0f });
    for (const auto& p : original)
        if (p.beat >= *end) map.push_back(p);
    return map;
}
}
