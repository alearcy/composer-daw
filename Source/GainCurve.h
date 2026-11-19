#pragma once
#include <juce_data_structures/juce_data_structures.h>
#include "AudioQuantise.h"
#include "CurveSegment.h"
#include <algorithm>
#include <cmath>
#include <vector>

// D77 gain-trim curve of an audio part (Specs/D77-Gain-Trim-Automation.md). Pure: no session, no Tracktion edit.
//
// Points are anchored to the audio material: their time is the part's original file seconds ("source"), so moving,
// copying, splitting, trimming, stretching (D71/D73) and reversing (D72) the part never rewrites them. A part with
// takes (D76) anchors them to its content seconds instead (its takes are different files). Each point's level is
// relative to the part gain (D72); the line the composer sees is the total, part gain plus curve, on the gain
// line's scale (0 dB at 70 % of the height, +24 dB at the top, silence at the bottom). The curve is interpolated on
// that scale (with D61's bend), so the drawing is exactly what plays.
namespace composer::gainCurve
{
inline constexpr double silentDb = -100.0, maximumDb = 24.0;
inline constexpr double unityPosition = 0.7;

struct Point
{
    double time = 0, db = 0, bend = 0;
    bool operator==(const Point&) const = default;
};

// The gain line's scale: a position 0…1 for a total level in dB, and back. Silence (−∞) is 0.
inline double positionOf(double db)
{
    if (db <= silentDb) return 0.0;
    const auto d = std::min(maximumDb, db);
    return d >= 0 ? unityPosition + (1.0 - unityPosition) * d / maximumDb : unityPosition * std::pow(10.0, d / 40.0);
}
inline double dbOf(double position)
{
    if (position >= unityPosition) return std::min(maximumDb, (position - unityPosition) / (1.0 - unityPosition) * maximumDb);
    if (position <= positionOf(silentDb + 1.0e-9) + 1.0e-12) return silentDb;
    return std::max(silentDb, 40.0 * std::log10(position / unityPosition));
}
inline double gainOf(double db) { return db <= silentDb ? 0.0 : std::pow(10.0, db / 20.0); }

// Sorted by time (stable), each level clamped.
std::vector<Point> normalised(std::vector<Point>);

// The total level (dB) at a time: held before the first point and after the last; part gain alone without points.
double totalDbAt(const std::vector<Point>&, double partGainDb, double time);
// The position (0…1) of the total at a time.
double positionAt(const std::vector<Point>&, double partGainDb, double time);

// Persistence: a GAINCURVE child of the clip's state with one POINT per point. No child = no curve.
extern const juce::Identifier curveType, pointType;
std::vector<Point> read(const juce::ValueTree& clipState);
void write(juce::ValueTree& clipState, const std::vector<Point>&, juce::UndoManager*);

// How a part's anchor seconds land on the edit's timeline. A plain part: content seconds (from start − offset) are
// the anchor times the stretch, mirrored inside the played file when reversed, and through the warp map when it has
// markers (as the views draw it). A part with takes: the anchor is the content second itself.
struct Mapping
{
    double origin = 0;   // edit seconds of content second 0
    double stretch = 1;  // D71
    double whole = 0;    // the played file's length in file seconds (the copy and the original are equally long)
    bool reversed = false;
    std::vector<audioQuantise::Marker> markers; // D73 warp map, source → warp seconds; empty without one
    double editOf(double anchor) const;
    double anchorOf(double editSeconds) const;
};

// The curve as the part plays it, for the playback stage: edit seconds (increasing) and the total's position at each,
// interpolated linearly between samples. Samples land on every point, on each warp marker and densely along bent
// segments, inside [from, to] (the part's edit time), so the linear interpolation matches the drawn curve.
struct Played
{
    std::vector<double> seconds;
    std::vector<float> positions;
    double partGainDb = 0;
    bool operator==(const Played&) const = default;
};
Played played(const std::vector<Point>&, double partGainDb, const Mapping&, double from, double to);

// The relative gain (linear, the stage's own: total minus the part gain) at edit seconds `t`, from a Played curve.
// `hint` speeds up monotonic lookups (the index of the last segment found).
float relativeGainAt(const Played&, double t, size_t& hint);
}
