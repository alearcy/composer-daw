#pragma once
#include "Conductor.h"
#include "MeterMap.h"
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
    bool timeline = false; // D113: the whole timeline, not a run of tracks; `tracks` is empty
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
    // Where something that starts at `beat` goes. Inside removed time it lands on the junction.
    double moved(double beat) const
    {
        if (insert) return beat >= at - epsilon ? beat + length : beat;
        if (beat < at - epsilon) return beat;
        return beat >= end() - epsilon ? beat - length : at;
    }
    bool removes(double beat) const { return !insert && beat >= at - epsilon && beat < end() - epsilon; }
};

// A range marker, chord, block or locator pair. Empty when it disappears; one that straddles inserted time stretches.
inline std::optional<std::pair<double, double>> span(double start, double end, const TimeEdit& t)
{
    const auto from = t.moved(start);
    const auto to = t.insert ? (end > t.at + epsilon ? end + t.length : end) : t.moved(end);
    if (to - from < epsilon) return std::nullopt;
    return std::pair { from, to };
}

// Events in force until the next one (scales, transpositions, meters). Of those inside removed time the last one
// survives at the junction.
template <class Event>
std::vector<Event> events(std::vector<Event> list, double Event::*start, const TimeEdit& t)
{
    std::stable_sort(list.begin(), list.end(), [start](const Event& a, const Event& b) { return a.*start < b.*start; });
    std::vector<Event> result;
    for (auto event : list)
    {
        event.*start = !t.insert && event.*start <= t.end() + epsilon && event.*start >= t.at - epsilon ? t.at : t.moved(event.*start);
        if (!result.empty() && std::abs(result.back().*start - event.*start) < epsilon) result.back() = event;
        else result.push_back(event);
    }
    return result;
}

// A change from `from` on that no longer sits on a bar line of the one before it moves to the next bar line.
inline std::vector<meter::Change> barLines(const std::vector<meter::Change>& shifted, double from)
{
    std::vector<meter::Change> result;
    for (auto change : shifted)
    {
        if (!result.empty() && change.startBeat >= from - epsilon)
        {
            const auto& previous = result.back();
            const auto bar = meter::barLength(previous);
            const auto bars = std::ceil((change.startBeat - previous.startBeat) / bar - 1.0e-6);
            change.startBeat = previous.startBeat + std::max(1.0, bars) * bar;
        }
        // Two changes pushed onto one bar line: the later one is in force from there.
        if (!result.empty() && change.startBeat <= result.back().startBeat + epsilon) result.back() = { result.back().startBeat, change.numerator, change.denominator };
        else result.push_back(change);
    }
    return result;
}
inline std::vector<meter::Change> meters(const std::vector<meter::Change>& map, const TimeEdit& t)
{
    return barLines(events(map, &meter::Change::startBeat, t), t.at);
}

// The tempo of what stays and what moves is unchanged; inserted time holds the tempo in force where it starts.
inline std::vector<conductor::Point> tempoMap(const std::vector<conductor::Point>& map, const TimeEdit& t)
{
    constexpr double tick = 1.0 / 960.0;
    if (map.empty() || t.length < epsilon || (t.insert && map.size() == 1)) return map;
    const auto curveAt = [&](double beat)
    {
        float curve = map.front().curve;
        for (const auto& p : map)
            if (p.beat <= beat + epsilon) curve = p.curve;
        return curve;
    };
    const bool ramping = t.at > epsilon && curveAt(t.at - tick) == 0.0f;
    std::vector<conductor::Point> result;
    for (const auto& p : map)
        if (p.beat < t.at - epsilon) result.push_back(p);
    if (t.insert)
    {
        const auto here = std::find_if(map.begin(), map.end(), [&](const auto& p) { return std::abs(p.beat - t.at) < epsilon; });
        const bool onPoint = here != map.end();
        if (onPoint)
        {
            // A ramp arriving at the point reaches it; a step before it keeps holding.
            result.push_back({ t.at, ramping ? here->bpm : conductor::bpmAt(map, t.at - tick), 1.0f });
        }
        else if (curveAt(t.at) == 0.0f)
        {
            const auto bpm = conductor::bpmAt(map, t.at);
            result.push_back({ t.at, bpm, 1.0f });
            result.push_back({ t.at + t.length, bpm, 0.0f });
        }
        for (auto p : map)
            if (p.beat >= t.at - epsilon) { p.beat += t.length; result.push_back(p); }
    }
    else
    {
        const auto after = conductor::bpmAt(map, t.end());
        if (ramping && std::abs(conductor::bpmAt(map, t.at - tick) - after) > 1.0e-3)
            result.push_back({ t.at - tick, conductor::bpmAt(map, t.at - tick), 1.0f });
        result.push_back({ t.at, after, curveAt(t.end()) });
        for (auto p : map)
            if (p.beat > t.end() + epsilon) { p.beat -= t.length; result.push_back(p); }
        // A held junction at the tempo already held says nothing.
        for (size_t i = result.size(); --i > 0;)
            if (std::abs(result[i].beat - t.at) < epsilon && result[i].curve != 0.0f && result[i - 1].curve != 0.0f
                && std::abs(result[i].bpm - result[i - 1].bpm) < 1.0e-6)
                result.erase(result.begin() + static_cast<std::ptrdiff_t>(i));
    }
    std::stable_sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.beat < b.beat; });
    return result;
}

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

// D113: an item that straddles inserted time is split around it; removed time shortens it.
inline std::vector<std::pair<double, double>> pieces(double start, double end, const TimeEdit& t)
{
    if (t.insert && start < t.at - epsilon && end > t.at + epsilon) return { { start, t.at }, { t.end(), end + t.length } };
    if (const auto moved = span(start, end, t)) return { *moved };
    return {};
}

// D113: the events a copy holds, relative to its start: the one in force there (`first`, start 0) and those inside.
template <class Event>
std::vector<Event> eventsWithin(const std::vector<Event>& list, double Event::*start, const Event& first, double from, double to)
{
    std::vector<Event> result { first };
    result.front().*start = 0;
    for (auto event : list)
        if (event.*start > from + epsilon && event.*start < to - epsilon)
        {
            event.*start -= from;
            result.push_back(event);
        }
    return result;
}

// D113: events in force of a list already shifted by an insert, with a copy written into the slot [at, at + length).
// `restore` is what was in force at `at` before the insert: it takes over again after the slot. `assign` gives the new
// events their ids. A copy that says only what is already in force changes nothing.
template <class Event>
std::vector<Event> slot(std::vector<Event> list, double Event::*start, const std::vector<Event>& copy, Event restore, double at,
                        double length, const std::function<bool(const Event&, const Event&)>& same, const std::function<void(Event&)>& assign)
{
    if (copy.size() == 1 && same(copy.front(), restore)) return list;
    const auto end = at + length;
    std::erase_if(list, [&](const Event& e) { return e.*start > at - epsilon && e.*start < end - epsilon; });
    const bool restored = std::any_of(list.begin(), list.end(), [&](const Event& e) { return std::abs(e.*start - end) < epsilon; });
    for (auto event : copy)
    {
        event.*start += at;
        assign(event);
        list.push_back(event);
    }
    if (!restored)
    {
        restore.*start = end;
        assign(restore);
        list.push_back(restore);
    }
    std::stable_sort(list.begin(), list.end(), [start](const Event& a, const Event& b) { return a.*start < b.*start; });
    return list;
}

// D113: the tempo a copy holds, relative to its start: what is in force there, then the points inside.
inline std::vector<conductor::Point> tempoWithin(const std::vector<conductor::Point>& map, double from, double to)
{
    float curve = 1.0f;
    for (const auto& p : map)
        if (p.beat <= from + epsilon) curve = p.curve;
    std::vector<conductor::Point> result { { 0.0, conductor::bpmAt(map, from), curve } };
    for (auto p : map)
        if (p.beat > from + epsilon && p.beat < to - epsilon)
        {
            p.beat -= from;
            result.push_back(p);
        }
    return result;
}

// D113: a tempo map already shifted by an insert, with a copy written into the slot [at, at + length). `before` is the
// map as it was: its tempo at `at` takes over again after the slot, ramp or hold as it was.
inline std::vector<conductor::Point> tempoSlot(std::vector<conductor::Point> map, const std::vector<conductor::Point>& copy,
                                               const std::vector<conductor::Point>& before, double at, double length)
{
    float curve = 1.0f;
    for (const auto& p : before)
        if (p.beat <= at + epsilon) curve = p.curve;
    const auto held = conductor::bpmAt(before, at);
    if (copy.size() == 1 && std::abs(copy.front().bpm - held) < 1.0e-6) return map;
    const auto end = at + length;
    std::erase_if(map, [&](const conductor::Point& p) { return p.beat > at - epsilon && p.beat < end - epsilon; });
    const bool restored = std::any_of(map.begin(), map.end(), [&](const conductor::Point& p) { return std::abs(p.beat - end) < epsilon; });
    for (auto p : copy)
    {
        p.beat += at;
        map.push_back(p);
    }
    if (!restored) map.push_back({ end, held, curve });
    std::stable_sort(map.begin(), map.end(), [](const auto& a, const auto& b) { return a.beat < b.beat; });
    return map;
}

// D113: what stays of an item once [from, to) is removed from it: up to two pieces, the later one after the gap.
inline std::vector<std::pair<double, double>> outside(double start, double end, double from, double to)
{
    std::vector<std::pair<double, double>> result;
    if (start < from - epsilon) result.push_back({ start, std::min(end, from) });
    if (end > to + epsilon) result.push_back({ std::max(start, to), end });
    return result;
}
}
