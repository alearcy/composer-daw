#pragma once
#include "RackMidiContext.h"
#include <algorithm>
#include <vector>

namespace composer::midi
{
inline constexpr int noDirection = -2, unavailableDirection = -1;

// Built with the graph; callbacks read numeric positions and row indices only.
struct DirectionSpan
{
    double startBeat = 0, endBeat = 0, startSeconds = 0, endSeconds = 0;
    int row = unavailableDirection;
};
struct DirectionPart
{
    std::uint64_t id = 0;
    double visibleStart = 0, visibleEnd = 0;
    std::vector<DirectionSpan> spans;
};
struct DirectionSnapshot
{
    std::uint64_t target = 0, epoch = 0;
    bool valid = true, supportedPath = true;
    std::vector<DirectionPart> parts;

    const DirectionPart* find(std::uint64_t id) const noexcept
    {
        const auto at = std::lower_bound(parts.begin(), parts.end(), id,
            [](const DirectionPart& p, std::uint64_t value) { return p.id < value; });
        return at != parts.end() && at->id == id ? &*at : nullptr;
    }
    int rowFor(const AttackContext& context) const noexcept
    {
        if (!context.isDirected()) return noDirection;
        if (context.target != target) return unavailableDirection;
        const auto* part = find(context.part);
        if (part == nullptr || !valid) return unavailableDirection;
        const bool beats = context.generated || context.position == AttackContext::Position::editBeats;
        const auto time = context.generated ? context.generatedBeat : context.sourceTime;
        if (!std::isfinite(time) || (!context.generated && context.position == AttackContext::Position::unbound))
            return unavailableDirection;
        if (context.generated && (time < part->visibleStart || time >= part->visibleEnd)) return noDirection;
        const auto at = std::upper_bound(part->spans.begin(), part->spans.end(), time,
            [beats](double value, const DirectionSpan& span) { return value < (beats ? span.startBeat : span.startSeconds); });
        if (at == part->spans.begin()) return unavailableDirection;
        const auto& span = *std::prev(at);
        return time < (beats ? span.endBeat : span.endSeconds) ? span.row : unavailableDirection;
    }
};
}
