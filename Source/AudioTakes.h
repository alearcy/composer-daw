#pragma once
#include <tracktion_engine/tracktion_engine.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <optional>
#include <vector>

// D76 audio takes. An audio part with takes is a *host* wave clip: it holds the takes and the comp under a
// COMPOSER_TAKES child (the same child a D66 MIDI part uses) and never plays itself (Tracktion `disabled`).
// What plays is a set of ordinary wave clips, the *segments*, one per comp section and take region, rebuilt
// from the host by the session after every edit, inside the same undo step. Every time here is in *content
// seconds*: seconds from the host's content origin (its start minus its offset), so moving, trimming and
// splitting the host carry the takes as they carry a normal part's audio. Pure functions, no Tracktion.
namespace composer::audioTakes
{
inline const juce::Identifier rootID { "COMPOSER_TAKES" }, takeID { "TAKE" }, regionID { "REGION" }, sectionID { "SECTION" },
    // Section: content start (the first at `origin`), take index, the cut's own crossfade (absent = the project
    // default) and its shape. A take: its slip. A region: source reference, content start, length, file offset,
    // gain (dB) and the fades it had as a part.
    startID { "s" }, takeIndexID { "t" }, fadeID { "x" }, equalGainID { "xg" }, slipID { "slip" },
    sourceID { "source" }, lengthID { "l" }, offsetID { "o" }, gainID { "g" }, fadeInID { "fi" }, fadeOutID { "fo" },
    fadeInShapeID { "fis" }, fadeOutShapeID { "fos" },
    // On a segment clip: the host's item id. On a host: its take group (tracks recorded in one pass).
    segmentOfID { "composerTakeSegment" }, groupID { "composerTakeGroup" },
    // Edit: the default comp crossfade in seconds (absent = 10 ms). Lane state: a take gain in dB.
    defaultFadeID { "composerCompCrossfade" }, laneGainID { "gain" };
inline constexpr double origin = -1.0e9, epsilon = 1.0e-9;
inline constexpr double defaultFade = 0.010, maximumFade = 0.200, minimumGain = -30.0, maximumGain = 12.0;

struct Region
{
    juce::String source;
    double start = 0, length = 0, offset = 0, gainDb = 0;
    double fadeIn = 0, fadeOut = 0;
    int fadeInShape = 0, fadeOutShape = 0; // Tracktion AudioFadeCurve::Type; 0 = its default
    bool operator==(const Region&) const = default;
};
struct Take
{
    std::vector<Region> regions;
    double slip = 0;
    bool operator==(const Take&) const = default;
};
struct Section
{
    double start = 0;
    int take = 0;
    double fade = -1;       // the crossfade at this section's start, seconds; < 0 = the project default
    bool equalGain = false; // its shape: Equal gain, else Equal power
    bool operator==(const Section&) const = default;
};
using Comp = std::vector<Section>;
struct State
{
    std::vector<Take> takes;
    Comp comp;
    bool operator==(const State&) const = default;
};

// ---- The comp --------------------------------------------------------------------------------------
inline int at(const Comp& comp, double time)
{
    int take = comp.empty() ? 0 : comp.front().take;
    for (const auto& section : comp)
    {
        if (section.start > time + epsilon) break;
        take = section.take;
    }
    return take;
}
// Sorted, the first at origin, a later section at the same start replacing an earlier one, no repeats (a cut
// between two sections of one take goes, with its crossfade).
inline Comp normalised(Comp comp)
{
    if (comp.empty()) return { { origin, 0 } };
    std::stable_sort(comp.begin(), comp.end(), [](const Section& a, const Section& b) { return a.start < b.start; });
    Comp unique;
    for (const auto& section : comp)
    {
        if (!unique.empty() && std::abs(unique.back().start - section.start) <= epsilon) unique.back() = section;
        else unique.push_back(section);
    }
    unique.front().start = origin;
    unique.front().fade = -1;
    unique.front().equalGain = false;
    Comp result;
    for (const auto& section : unique)
        if (result.empty() || result.back().take != section.take) result.push_back(section);
    return result;
}
// `take` plays over [from, to); the rest is unchanged. A cut that stays where it was keeps its crossfade.
inline Comp with(const Comp& comp, double from, double to, int take)
{
    if (!(to > from + epsilon)) return normalised(comp);
    const auto cutAt = [&comp](double time) -> std::optional<Section>
    {
        for (const auto& section : comp) if (std::abs(section.start - time) <= epsilon) return section;
        return std::nullopt;
    };
    Comp result;
    for (const auto& section : comp) if (section.start < from - epsilon) result.push_back(section);
    Section first { from, take };
    if (const auto kept = cutAt(from)) { first.fade = kept->fade; first.equalGain = kept->equalGain; }
    result.push_back(first);
    Section after { to, at(comp, to) };
    if (const auto kept = cutAt(to)) { after.fade = kept->fade; after.equalGain = kept->equalGain; }
    result.push_back(after);
    for (const auto& section : comp) if (section.start > to + epsilon) result.push_back(section);
    return normalised(result);
}
// The ranges [start, end) where take plays, clipped to [from, to).
inline std::vector<std::pair<double, double>> ranges(const Comp& comp, int take, double from, double to)
{
    std::vector<std::pair<double, double>> result;
    for (size_t i = 0; i < comp.size(); ++i)
    {
        if (comp[i].take != take) continue;
        const double start = std::max(from, comp[i].start), end = std::min(to, i + 1 < comp.size() ? comp[i + 1].start : to);
        if (end > start + epsilon) result.emplace_back(start, end);
    }
    return result;
}
// The cuts strictly inside (from, to).
inline std::vector<double> cuts(const Comp& comp, double from, double to)
{
    std::vector<double> result;
    for (size_t i = 1; i < comp.size(); ++i)
        if (comp[i].start > from + epsilon && comp[i].start < to - epsilon) result.push_back(comp[i].start);
    return result;
}
inline Comp shifted(Comp comp, double delta)
{
    for (auto& section : comp) if (section.start > origin + 1.0) section.start += delta;
    return comp;
}
// Its sections pass to the previous take (the next for take 0) and the later takes move down.
inline State without(State state, int take)
{
    if (take < 0 || take >= static_cast<int>(state.takes.size())) return state;
    const int heir = take > 0 ? take - 1 : 1;
    for (auto& section : state.comp)
    {
        if (section.take == take) section.take = heir;
        if (section.take > take) --section.take;
    }
    state.takes.erase(state.takes.begin() + take);
    state.comp = normalised(state.comp);
    return state;
}

// ---- Reading and writing -----------------------------------------------------------------------------
inline double number(const juce::ValueTree& v, const juce::Identifier& id, double fallback = 0)
{
    const auto value = v[id];
    return value.isVoid() ? fallback : static_cast<double>(value);
}
inline juce::ValueTree root(const juce::ValueTree& host) { return host.getChildWithName(rootID); }
inline bool isHost(const juce::ValueTree& clip) { return root(clip).isValid(); }
inline State read(const juce::ValueTree& host)
{
    State state;
    for (const auto& child : root(host))
    {
        if (child.hasType(takeID))
        {
            Take take;
            take.slip = number(child, slipID);
            for (const auto& r : child)
                if (r.hasType(regionID))
                    take.regions.push_back({ r[sourceID].toString(), number(r, startID), number(r, lengthID), number(r, offsetID), number(r, gainID),
                                             number(r, fadeInID), number(r, fadeOutID), static_cast<int>(number(r, fadeInShapeID)),
                                             static_cast<int>(number(r, fadeOutShapeID)) });
            state.takes.push_back(std::move(take));
        }
        else if (child.hasType(sectionID))
            state.comp.push_back({ number(child, startID), static_cast<int>(number(child, takeIndexID)), number(child, fadeID, -1),
                                   static_cast<bool>(child[equalGainID]) });
    }
    state.comp = normalised(state.comp);
    return state;
}
inline juce::ValueTree toTree(const State& state)
{
    juce::ValueTree tree(rootID);
    for (const auto& take : state.takes)
    {
        juce::ValueTree t(takeID);
        if (std::abs(take.slip) > epsilon) t.setProperty(slipID, take.slip, nullptr);
        for (const auto& region : take.regions)
        {
            juce::ValueTree r(regionID);
            r.setProperty(sourceID, region.source, nullptr);
            r.setProperty(startID, region.start, nullptr);
            r.setProperty(lengthID, region.length, nullptr);
            r.setProperty(offsetID, region.offset, nullptr);
            if (std::abs(region.gainDb) > epsilon) r.setProperty(gainID, region.gainDb, nullptr);
            if (region.fadeIn > epsilon) r.setProperty(fadeInID, region.fadeIn, nullptr);
            if (region.fadeOut > epsilon) r.setProperty(fadeOutID, region.fadeOut, nullptr);
            if (region.fadeInShape != 0) r.setProperty(fadeInShapeID, region.fadeInShape, nullptr);
            if (region.fadeOutShape != 0) r.setProperty(fadeOutShapeID, region.fadeOutShape, nullptr);
            t.appendChild(r, nullptr);
        }
        tree.appendChild(t, nullptr);
    }
    for (const auto& section : normalised(state.comp))
    {
        juce::ValueTree s(sectionID);
        s.setProperty(startID, section.start, nullptr);
        s.setProperty(takeIndexID, section.take, nullptr);
        if (section.fade >= 0) s.setProperty(fadeID, section.fade, nullptr);
        if (section.equalGain) s.setProperty(equalGainID, true, nullptr);
        tree.appendChild(s, nullptr);
    }
    return tree;
}
// Replaces the host's takes and comp (one undoable change) when they differ.
inline void write(juce::ValueTree host, const State& state, juce::UndoManager* um)
{
    if (isHost(host) && read(host) == state) return;
    if (auto r = root(host); r.isValid()) host.removeChild(r, um);
    host.appendChild(toTree(state), um);
}

// ---- What plays --------------------------------------------------------------------------------------
// One wave clip of the comp: [start, end) content seconds of `source` from `offset`, with its gain and fades.
struct Segment
{
    juce::String source;
    double start = 0, end = 0, offset = 0, gainDb = 0;
    double fadeIn = 0, fadeOut = 0;
    int fadeInShape = 0, fadeOutShape = 0;
    bool operator==(const Segment&) const = default;
};
struct Host
{
    double from = 0, to = 0;          // the host's content range: [offset, offset + length)
    double fadeIn = 0, fadeOut = 0;   // the host's own edge fades
    int fadeInShape = 0, fadeOutShape = 0;
    double gainDb = 0;                // the host's gain
};
// Tracktion's curve numbers (AudioFadeCurve::Type): linear 1, convex 2.
inline constexpr int linearShape = 1, convexShape = 2;

// The crossfade of each cut inside the host, its length fitted between its neighbouring cuts and the host's
// edges (each side gets at most the neighbouring section's length, so two crossfades never cross).
inline std::vector<double> fittedFades(const Comp& comp, double from, double to, double fallback)
{
    std::vector<double> starts { from }, result;
    std::vector<size_t> index;
    for (size_t i = 1; i < comp.size(); ++i)
        if (comp[i].start > from + epsilon && comp[i].start < to - epsilon) { starts.push_back(comp[i].start); index.push_back(i); }
    starts.push_back(to);
    for (size_t k = 0; k < index.size(); ++k)
    {
        const auto& section = comp[index[k]];
        const double own = std::clamp(section.fade >= 0 ? section.fade : fallback, 0.0, maximumFade);
        const double before = starts[k + 1] - starts[k], after = starts[k + 2] - starts[k + 1];
        result.push_back(std::min({ own, before, after }));
    }
    return result;
}

// `solo`: the take played over the whole host instead of the comp (D76 Solo take).
inline std::vector<Segment> segments(const State& state, const Host& host, double fallbackFade, const std::vector<double>& laneGains,
                                     std::optional<int> solo = std::nullopt)
{
    std::vector<Segment> result;
    if (state.takes.empty() || !(host.to > host.from + epsilon)) return result;
    const Comp comp = solo ? Comp { { origin, *solo } } : normalised(state.comp);
    // The sections inside the host: [start, end), take, and the crossfade at each inner edge.
    struct Span { double start, end; int take; double fadeIn = 0, fadeOut = 0; int shapeIn = convexShape, shapeOut = convexShape; bool atFrom = false, atTo = false; };
    std::vector<Span> spans;
    for (size_t i = 0; i < comp.size(); ++i)
    {
        const double a = std::max(host.from, comp[i].start), b = std::min(host.to, i + 1 < comp.size() ? comp[i + 1].start : host.to);
        if (b > a + epsilon) spans.push_back({ a, b, comp[i].take });
    }
    const auto fades = fittedFades(comp, host.from, host.to, fallbackFade);
    for (size_t k = 0; k + 1 < spans.size(); ++k)
    {
        double fade = k < fades.size() ? fades[k] : 0;
        int shape = convexShape;
        for (const auto& section : comp)
            if (std::abs(section.start - spans[k].end) <= epsilon && section.equalGain) shape = linearShape;
        spans[k].fadeOut = fade; spans[k].shapeOut = shape;
        spans[k + 1].fadeIn = fade; spans[k + 1].shapeIn = shape;
    }
    if (!spans.empty()) { spans.front().atFrom = true; spans.back().atTo = true; }
    for (const auto& span : spans)
    {
        if (span.take < 0 || span.take >= static_cast<int>(state.takes.size())) continue;
        const auto& take = state.takes[static_cast<size_t>(span.take)];
        const double lane = span.take < static_cast<int>(laneGains.size()) ? laneGains[static_cast<size_t>(span.take)] : 0.0;
        // Each crossfade is centred on its cut: the span reaches half of it into each neighbour.
        const double a = span.atFrom ? span.start : span.start - span.fadeIn / 2, b = span.atTo ? span.end : span.end + span.fadeOut / 2;
        for (const auto& region : take.regions)
        {
            const double rs = region.start + take.slip, re = rs + region.length;
            const double s = std::max(a, rs), e = std::min(b, re);
            if (!(e > s + epsilon)) continue;
            Segment segment { region.source, s, e, region.offset + (s - rs), region.gainDb + lane + host.gainDb };
            // The fade at each end: the cut's crossfade, the host's edge fade, else the region's own fade.
            if (std::abs(s - a) <= epsilon && !span.atFrom) { segment.fadeIn = span.fadeIn; segment.fadeInShape = span.shapeIn; }
            else if (std::abs(s - host.from) <= epsilon) { segment.fadeIn = host.fadeIn; segment.fadeInShape = host.fadeInShape; }
            else if (std::abs(s - rs) <= epsilon) { segment.fadeIn = region.fadeIn; segment.fadeInShape = region.fadeInShape; }
            if (std::abs(e - b) <= epsilon && !span.atTo) { segment.fadeOut = span.fadeOut; segment.fadeOutShape = span.shapeOut; }
            else if (std::abs(e - host.to) <= epsilon) { segment.fadeOut = host.fadeOut; segment.fadeOutShape = host.fadeOutShape; }
            else if (std::abs(e - re) <= epsilon) { segment.fadeOut = region.fadeOut; segment.fadeOutShape = region.fadeOutShape; }
            result.push_back(segment);
        }
    }
    return result;
}
// The regions of one take as they sound with its slip, for drawing its lane.
inline std::vector<Region> slipped(const Take& take)
{
    auto result = take.regions;
    for (auto& region : result) region.start += take.slip;
    return result;
}
// The content range the takes cover (with slip).
inline std::pair<double, double> extent(const State& state)
{
    double from = std::numeric_limits<double>::max(), to = std::numeric_limits<double>::lowest();
    for (const auto& take : state.takes)
        for (const auto& region : slipped(take)) { from = std::min(from, region.start); to = std::max(to, region.start + region.length); }
    return from <= to ? std::pair { from, to } : std::pair { 0.0, 0.0 };
}
// Every content time moves by delta (the host's offset grew by delta, so nothing is heard elsewhere).
inline State shiftedState(State state, double delta)
{
    for (auto& take : state.takes)
        for (auto& region : take.regions) region.start += delta;
    state.comp = shifted(state.comp, delta);
    return state;
}
// A take's slip baked into its regions (joining hosts keeps what plays).
inline State bakedSlip(State state)
{
    for (auto& take : state.takes)
    {
        for (auto& region : take.regions) region.start += take.slip;
        take.slip = 0;
    }
    return state;
}
}
