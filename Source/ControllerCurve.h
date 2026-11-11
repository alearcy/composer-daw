#pragma once
#include <juce_core/juce_core.h>
#include "CurveSegment.h"
#include <algorithm>
#include <cmath>
#include <vector>

// The kit owns controller names; declared here so this model also builds inside Tracktion's TUs.
namespace composer::style { juce::String controllerName (int ccNumber); }

namespace composer::controller
{
// A controller value at a part-local beat. CC, channel pressure and aftertouch use 0..127; pitch bend
// uses its 14-bit range. Tracktion stores every 7-bit value scaled by 128 inside MidiControllerEvent.
struct Point
{
    double beat = 0;
    int value = 0;
    // D28 follow-up: the bend of the segment to the next point (curve::maximumBend bounds it); 0 is straight.
    double curve = 0;
    bool operator== (const Point&) const = default;
};

// MidiControllerEvent type codes we can edit as a lane. Values mirror Tracktion's extras so the model,
// the editor and the chase resolver agree; polyphonic aftertouch is per note and has no single lane.
inline constexpr int pitchBendType = 0x1005;
inline constexpr int channelPressureType = 0x1007;
inline constexpr int polyAftertouchType = 0x1004;
inline constexpr int programChangeType = 0x1001;

inline bool isControllerNumber (int type) noexcept { return type >= 0 && type < 128; }

// RPN/NRPN plumbing edits parameters; a lane of data-entry bytes has no meaning on its own.
inline bool isExcludedController (int type) noexcept
{
    return type == 6 || type == 38 || (type >= 96 && type <= 101);
}

inline bool isEditable (int type) noexcept
{
    return (isControllerNumber (type) && ! isExcludedController (type))
        || type == pitchBendType || type == channelPressureType;
}

inline bool isPitchBend (int type) noexcept { return type == pitchBendType; }

// Only the switch controllers behave as held steps (pedals and hold 2), as the design contract says.
inline bool isSwitch (int type) noexcept { return isControllerNumber (type) && type >= 64 && type <= 69; }

// Lanes whose segments ramp in playback and may bend; switches and every other type stay discrete.
inline bool isContinuous (int type) noexcept { return isEditable (type) && ! isSwitch (type); }

inline int maximumValue (int type) noexcept { return isPitchBend (type) ? 16383 : 127; }

inline int switchThreshold (int type) noexcept { return maximumValue (type) / 2; }

inline juce::String name (int type)
{
    if (isControllerNumber (type)) return style::controllerName (type);
    if (type == pitchBendType) return "Pitch Bend";
    if (type == channelPressureType) return "Channel Pressure";
    return "Controller";
}

inline int storedValue (int type, int value) noexcept
{
    const auto clamped = juce::jlimit (0, maximumValue (type), value);
    return isPitchBend (type) ? clamped : clamped << 7;
}

inline int editableValue (int type, int stored) noexcept
{
    return isPitchBend (type) ? stored : stored >> 7;
}

// Values are ordered by beat with at most one event per beat; a stroke replaces what it covers.
inline std::vector<Point> merge (const std::vector<Point>& existing, const std::vector<Point>& stroke, double epsilon = 1.0e-6)
{
    auto result = existing;
    std::sort (result.begin(), result.end(), [] (const Point& a, const Point& b) { return a.beat < b.beat; });
    for (const auto& point : stroke)
    {
        auto it = std::lower_bound (result.begin(), result.end(), point.beat,
                                    [] (const Point& a, double beat) { return a.beat < beat - 1.0e-6; });
        if (it != result.end() && std::abs (it->beat - point.beat) <= epsilon) it->value = point.value;
        else result.insert (it, point);
    }
    return result;
}

// Ramer–Douglas–Peucker over (beat, value) with the time axis normalised to the controller range, so a
// single tolerance in value units bounds the shape error in both directions.
inline std::vector<Point> simplify (const std::vector<Point>& points, int type, double tolerance, double minimumSpacing)
{
    if (points.size() <= 2) return points;
    const auto range = static_cast<double> (maximumValue (type));
    auto sorted = points;
    std::sort (sorted.begin(), sorted.end(), [] (const Point& a, const Point& b) { return a.beat < b.beat; });
    const auto firstBeat = sorted.front().beat;
    const auto span = sorted.back().beat - firstBeat;
    const auto scale = span > 0 ? range / span : 1.0;
    std::vector<size_t> keep { 0, sorted.size() - 1 };
    struct Segment { size_t first, last; };
    std::vector<Segment> stack { { 0, sorted.size() - 1 } };
    while (! stack.empty())
    {
        const auto segment = stack.back();
        stack.pop_back();
        if (segment.last <= segment.first + 1) continue;
        const auto x0 = (sorted[segment.first].beat - firstBeat) * scale;
        const auto y0 = static_cast<double> (sorted[segment.first].value);
        const auto x1 = (sorted[segment.last].beat - firstBeat) * scale;
        const auto y1 = static_cast<double> (sorted[segment.last].value);
        const auto dx = x1 - x0, dy = y1 - y0;
        const auto length = std::sqrt (dx * dx + dy * dy);
        double worst = 0;
        size_t worstIndex = segment.first;
        for (auto i = segment.first + 1; i < segment.last; ++i)
        {
            const auto x = (sorted[i].beat - firstBeat) * scale;
            const auto y = static_cast<double> (sorted[i].value);
            const auto distance = length > 0 ? std::abs (dy * (x - x0) - dx * (y - y0)) / length
                                             : std::hypot (x - x0, y - y0);
            if (distance > worst) { worst = distance; worstIndex = i; }
        }
        if (worst <= tolerance) continue;
        keep.push_back (worstIndex);
        stack.push_back ({ segment.first, worstIndex });
        stack.push_back ({ worstIndex, segment.last });
    }
    std::sort (keep.begin(), keep.end());
    keep.erase (std::unique (keep.begin(), keep.end()), keep.end());
    // Enforce a minimum beat spacing between interior points; endpoints are always kept.
    std::vector<Point> result;
    result.push_back (sorted.front());
    for (auto index : keep)
    {
        if (index == 0 || index + 1 == sorted.size()) continue;
        if (sorted[index].beat - result.back().beat < minimumSpacing) continue;
        if (sorted.back().beat - sorted[index].beat < minimumSpacing) continue;
        result.push_back (sorted[index]);
    }
    result.push_back (sorted.back());
    if (result.size() >= sorted.size()) return sorted;
    return result;
}

// The segment from `a` to the next point `b`, in (beat, controller value).
inline curve::Segment segment (const Point& a, const Point& b)
{
    return curve::segment (a.beat, a.value, b.beat, b.value, a.curve);
}

inline bool bendable (int type, const Point& a, const Point& b) noexcept
{
    return isContinuous (type) && b.beat - a.beat > 1.0e-9 && a.value != b.value;
}

// The value the lane plays at a part-local beat: held before the first and after the last point,
// held steps for switches, the (bent) segment otherwise.
inline double valueAt (const std::vector<Point>& points, int type, double beat)
{
    if (points.empty()) return 0;
    if (beat <= points.front().beat) return points.front().value;
    if (beat >= points.back().beat) return points.back().value;
    for (size_t i = 0; i + 1 < points.size(); ++i)
    {
        const auto& a = points[i];
        const auto& b = points[i + 1];
        if (beat < a.beat || beat >= b.beat) continue;
        return isContinuous (type) ? curve::valueAt (segment (a, b), beat) : a.value;
    }
    return points.back().value;
}

// Playback sampling of a ramp: 1/128 beat (about 4 ms at 120 BPM) bounds the generated events.
inline constexpr double rampResolution = 1.0 / 128.0;

// The values played between authored points `a` and `b` (strictly inside), only where they change.
template <typename Emit>
void forEachRampValue (int type, const Point& a, const Point& b, Emit&& emit)
{
    if (! bendable (type, a, b)) return;
    curve::forEachStep (segment (a, b), a.value, 0, maximumValue (type), rampResolution, emit);
}
}
