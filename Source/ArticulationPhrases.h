#pragma once
#include <array>
#include <algorithm>
#include <cstddef>
#include <cmath>
#include <limits>

namespace composer::midi
{
// Musical times, before Advance: equal-time chord attacks cannot become each other's predecessor.
class ArticulationPhrases
{
public:
    bool attack(int channel, int row, double time, double end) noexcept
    {
        if (!std::isfinite(time) || !std::isfinite(end) || end < time) return false;
        if (time < latest) clear(); // a new loop repetition never inherits the previous phrase
        latest = time;
        auto& channels = states[static_cast<size_t>(channel - 1)];
        for (size_t r = 0; r < channels.size(); ++r) if (static_cast<int>(r) != row) channels[r] = {};
        auto& state = channels[static_cast<size_t>(row)];
        if (time > state.start)
        {
            state.previousEnd = std::max(state.previousEnd, state.end);
            state.start = time; state.end = end;
        }
        else state.end = std::max(state.end, end);
        const bool connected = state.previousEnd > time;
        if (!connected) state.phraseStart = time;
        return connected;
    }
    double sinceStart(int channel, int row, double time) const noexcept
    { return std::max(0.0, time - states[static_cast<size_t>(channel - 1)][static_cast<size_t>(row)].phraseStart); }
    void clear() noexcept { states = {}; latest = -std::numeric_limits<double>::infinity(); }
private:
    struct State
    {
        double start = -std::numeric_limits<double>::infinity();
        double end = -std::numeric_limits<double>::infinity();
        double phraseStart = 0;
        double previousEnd = -std::numeric_limits<double>::infinity();
    };
    std::array<std::array<State, 16>, 16> states {};
    double latest = -std::numeric_limits<double>::infinity();
};
}
