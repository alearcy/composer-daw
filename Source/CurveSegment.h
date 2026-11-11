#pragma once
#include <utility>
#include <tracktion_core/utilities/tracktion_Bezier.h>
#include <algorithm>
#include <cmath>

// One bent segment between two curve points, shared by automation lanes (D61) and controller lanes
// (D28): the painted shape, the bend handle and the played values all come from here. The bend is
// stored on the segment's first point in Tracktion's bounded quadratic range.
namespace composer::curve
{
inline constexpr double maximumBend = 0.5;

struct Segment
{
    double x1 = 0, y1 = 0, xb = 0, yb = 0, x2 = 0, y2 = 0;
    bool curved = false;
};

inline Segment segment(double x1, double y1, double x2, double y2, double bend)
{
    const auto c = std::clamp(bend, -maximumBend, maximumBend);
    if (std::abs(c) < 1.0e-6 || x2 - x1 < 1.0e-9 || std::abs(y2 - y1) < 1.0e-9)
        return { x1, y1, (x1 + x2) * 0.5, (y1 + y2) * 0.5, x2, y2, false };
    const auto [xb, yb] = tracktion::core::getBezierPoint(x1, y1, x2, y2, std::clamp(c * 2.0, -1.0, 1.0));
    return { x1, y1, xb, yb, x2, y2, true };
}

// The value at x inside the segment, within its two end values.
inline double valueAt(const Segment& s, double x)
{
    if (x <= s.x1) return s.y1;
    if (x >= s.x2) return s.y2;
    if (!s.curved) return s.y1 + (s.y2 - s.y1) * (x - s.x1) / (s.x2 - s.x1);
    const auto low = std::min(s.y1, s.y2), high = std::max(s.y1, s.y2);
    return std::clamp(tracktion::core::getBezierYFromX(x, s.x1, s.y1, s.xb, s.yb, s.x2, s.y2), low, high);
}

// Where the bend handle sits: the middle of the drawn curve.
inline std::pair<double, double> middle(const Segment& s)
{
    if (!s.curved) return { (s.x1 + s.x2) * 0.5, (s.y1 + s.y2) * 0.5 };
    const auto x = tracktion::core::getBezierXfromT(0.5, s.x1, s.xb, s.x2);
    return { x, valueAt(s, x) };
}

// D28 playback: the integer values a segment passes through, strictly between its end values, sampled
// every `resolution` x units and reported only when the value changes. Bounded by the segment's length.
template <typename Emit>
void forEachStep(const Segment& s, int startValue, int minimum, int maximum, double resolution, Emit&& emit)
{
    if (resolution <= 0 || s.x2 - s.x1 <= resolution) return;
    auto last = startValue;
    // The end point plays its own value on time; a bent segment is monotonic, so nothing follows it.
    const auto endValue = std::clamp(static_cast<int>(std::lround(s.y2)), minimum, maximum);
    const auto count = static_cast<long long>(std::ceil((s.x2 - s.x1) / resolution));
    for (long long i = 1; i < count; ++i)
    {
        const auto x = s.x1 + static_cast<double>(i) * resolution;
        if (x >= s.x2 - 1.0e-9) break;
        const auto value = std::clamp(static_cast<int>(std::lround(valueAt(s, x))), minimum, maximum);
        if (value == endValue) break;
        if (value == last) continue;
        emit(x, value);
        last = value;
    }
}
}
