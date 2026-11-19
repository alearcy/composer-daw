#include "GainCurve.h"

namespace composer::gainCurve
{
const juce::Identifier curveType { "GAINCURVE" }, pointType { "POINT" };

namespace
{
const juce::Identifier timeID { "t" }, dbID { "db" }, bendID { "bend" };

double clampDb(double db) { return std::isfinite(db) ? std::clamp(db, silentDb, maximumDb) : (db > 0 ? maximumDb : silentDb); }
}

std::vector<Point> normalised(std::vector<Point> points)
{
    points.erase(std::remove_if(points.begin(), points.end(), [](const Point& p) { return !std::isfinite(p.time); }), points.end());
    std::stable_sort(points.begin(), points.end(), [](const Point& a, const Point& b) { return a.time < b.time; });
    for (auto& p : points)
    {
        p.db = clampDb(p.db);
        p.bend = std::isfinite(p.bend) ? std::clamp(p.bend, -curve::maximumBend, curve::maximumBend) : 0.0;
    }
    return points;
}

double positionAt(const std::vector<Point>& points, double partGainDb, double time)
{
    const auto at = [partGainDb](const Point& p) { return positionOf(partGainDb + p.db); };
    if (points.empty()) return positionOf(partGainDb);
    if (time <= points.front().time) return at(points.front());
    if (time >= points.back().time) return at(points.back());
    const auto next = std::upper_bound(points.begin(), points.end(), time, [](double t, const Point& p) { return t < p.time; });
    const auto& b = *next;
    const auto& a = *(next - 1);
    return curve::valueAt(curve::segment(a.time, at(a), b.time, at(b), a.bend), time);
}

double totalDbAt(const std::vector<Point>& points, double partGainDb, double time)
{
    return dbOf(positionAt(points, partGainDb, time));
}

std::vector<Point> read(const juce::ValueTree& clipState)
{
    std::vector<Point> points;
    const auto child = clipState.getChildWithName(curveType);
    for (const auto& p : child)
        if (p.hasType(pointType)) points.push_back({ p[timeID], p[dbID], p[bendID] });
    return normalised(std::move(points));
}

void write(juce::ValueTree& clipState, const std::vector<Point>& points, juce::UndoManager* undo)
{
    auto child = clipState.getChildWithName(curveType);
    if (points.empty())
    {
        if (child.isValid()) clipState.removeChild(child, undo);
        return;
    }
    juce::ValueTree fresh(curveType);
    for (const auto& p : normalised(points))
    {
        juce::ValueTree point(pointType);
        point.setProperty(timeID, p.time, nullptr);
        point.setProperty(dbID, p.db, nullptr);
        if (std::abs(p.bend) > 1.0e-9) point.setProperty(bendID, p.bend, nullptr);
        fresh.appendChild(point, nullptr);
    }
    if (child.isValid())
    {
        if (child.isEquivalentTo(fresh)) return;
        clipState.removeChild(child, undo);
    }
    clipState.appendChild(fresh, undo);
}

double Mapping::editOf(double anchor) const
{
    auto file = markers.empty() ? anchor : audioQuantise::warpOf(markers, whole, anchor);
    if (reversed) file = whole - file;
    return origin + file * stretch;
}

double Mapping::anchorOf(double editSeconds) const
{
    auto file = (editSeconds - origin) / std::max(1.0e-9, stretch);
    if (reversed) file = whole - file;
    return markers.empty() ? file : audioQuantise::sourceOf(markers, whole, file);
}

Played played(const std::vector<Point>& points, double partGainDb, const Mapping& mapping, double from, double to)
{
    Played result;
    result.partGainDb = partGainDb;
    if (points.empty() || !(to > from)) return result;
    // Anchor times where the line may bend on the timeline: the points, the warp markers, and inside bent segments.
    std::vector<double> anchors;
    for (size_t i = 0; i < points.size(); ++i)
    {
        anchors.push_back(points[i].time);
        if (i + 1 < points.size() && std::abs(points[i].bend) > 1.0e-9)
        {
            constexpr int steps = 32;
            for (int k = 1; k < steps; ++k) anchors.push_back(points[i].time + (points[i + 1].time - points[i].time) * k / steps);
        }
    }
    for (const auto& marker : mapping.markers) anchors.push_back(marker.source);
    anchors.push_back(mapping.anchorOf(from));
    anchors.push_back(mapping.anchorOf(to));
    std::vector<double> seconds;
    for (const auto anchor : anchors)
        if (const auto t = mapping.editOf(anchor); t >= from - 1.0e-9 && t <= to + 1.0e-9) seconds.push_back(std::clamp(t, from, to));
    std::sort(seconds.begin(), seconds.end());
    seconds.erase(std::unique(seconds.begin(), seconds.end(), [](double a, double b) { return b - a < 1.0e-7; }), seconds.end());
    for (const auto t : seconds)
    {
        result.seconds.push_back(t);
        result.positions.push_back(static_cast<float>(positionAt(points, partGainDb, mapping.anchorOf(t))));
    }
    return result;
}

float relativeGainAt(const Played& curve, double t, size_t& hint)
{
    const auto count = curve.seconds.size();
    if (count == 0) return 1.0f;
    double position;
    if (t <= curve.seconds.front()) position = curve.positions.front();
    else if (t >= curve.seconds.back()) position = curve.positions.back();
    else
    {
        if (hint + 1 >= count || curve.seconds[hint] > t || curve.seconds[hint + 1] < t)
        {
            const auto next = std::upper_bound(curve.seconds.begin(), curve.seconds.end(), t);
            hint = static_cast<size_t>(std::max<std::ptrdiff_t>(0, (next - curve.seconds.begin()) - 1));
        }
        const auto t0 = curve.seconds[hint], t1 = curve.seconds[hint + 1];
        const auto k = t1 > t0 ? (t - t0) / (t1 - t0) : 0.0;
        position = curve.positions[hint] + (curve.positions[hint + 1] - curve.positions[hint]) * k;
    }
    const auto total = dbOf(position);
    if (total <= silentDb) return 0.0f;
    return static_cast<float>(std::pow(10.0, (total - curve.partGainDb) / 20.0));
}
}
