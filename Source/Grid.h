#pragma once
#include "MeterMap.h"
#include <juce_core/juce_core.h>
#include <algorithm>
#include <iterator>

namespace composer::grid
{
// D39: the project grid as pure arithmetic, shared by the piano roll and the arrangement. Steps are in
// quarter-note beats and every target restarts at a bar start from the meter map, so a triplet grid or
// an odd meter never drifts across bars.
enum class Mode { free, automatic, fixed };
enum class Feel { straight, triplet, dotted };
// `value` is a note denominator (1 = whole note … 64), or `bar` for one whole bar.
constexpr int bar = 0;
// Coarsest first; finer/coarser walk this list.
inline constexpr int values[] { bar, 1, 2, 4, 8, 16, 32, 64 };
// Auto keeps every grid line at least this far apart.
inline constexpr double minimumPixels = 16;

struct Setting
{
    Mode mode = Mode::fixed;
    int value = 16;
    Feel feel = Feel::straight;
    bool operator==(const Setting&) const = default;
};

inline bool isValue(int value) { return std::find(std::begin(values), std::end(values), value) != std::end(values); }

// Step inside a bar of `barLength` beats; Bar ignores the feel, and no step exceeds its bar.
inline double step(int value, Feel feel, double barLength)
{
    if (value == bar) return barLength;
    auto beats = 4.0 / value;
    if (feel == Feel::triplet) beats *= 2.0 / 3.0;
    if (feel == Feel::dotted) beats *= 1.5;
    return std::min(beats, barLength);
}

// The value in force: Auto picks the finest value at least `minimumPixels` wide, else Bar.
inline int resolve(const Setting& setting, double pixelsPerBeat, double barLength)
{
    if (setting.mode != Mode::automatic) return setting.value;
    for (auto it = std::rbegin(values); it != std::rend(values); ++it)
        if (*it != bar && step(*it, setting.feel, barLength) * pixelsPerBeat >= minimumPixels)
            return step(*it, setting.feel, barLength) < barLength - 1.0e-9 ? *it : bar;
    return bar;
}

enum class Rounding { nearest, down };

// Snap a project beat to the targets of the bar that contains it; the next bar start is a target too.
inline double snap(const std::vector<meter::Change>& changes, int value, Feel feel, double beat, Rounding rounding)
{
    meter::Bar containing;
    if (!meter::barAt(changes, beat, containing)) return beat;
    const auto beats = step(value, feel, containing.length);
    const auto lower = containing.start + std::floor((beat - containing.start) / beats + 1.0e-9) * beats;
    if (rounding == Rounding::down) return lower;
    const auto upper = std::min(lower + beats, containing.start + containing.length);
    return beat - lower <= upper - beat ? lower : upper;
}

// Grid line positions in [fromBeat, toBeat), bar starts included.
inline std::vector<double> lines(const std::vector<meter::Change>& changes, int value, Feel feel,
                                 double fromBeat, double toBeat)
{
    std::vector<double> result;
    for (const auto& b : meter::barsBetween(changes, fromBeat, toBeat))
    {
        const auto beats = step(value, feel, b.length);
        for (int i = 0; b.start + i * beats < b.start + b.length - 1.0e-9 && result.size() < 20000; ++i)
        {
            const auto position = b.start + i * beats;
            if (position >= fromBeat && position < toBeat) result.push_back(position);
        }
    }
    return result;
}

inline juce::String name(int value, Feel feel)
{
    if (value == bar) return "Battuta";
    return "1/" + juce::String(value) + (feel == Feel::triplet ? "T" : feel == Feel::dotted ? "." : "");
}
}
