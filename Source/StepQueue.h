#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <atomic>
#include <vector>

// D103: note events from one MIDI input thread to the message thread. One queue per device keeps
// it single-producer/single-consumer: the MIDI thread only pushes (no allocation, no locking, no
// GUI), the message thread drains it on the UI timer. A full queue drops the newest event and
// remembers it, so the host can report "Step input missed notes." instead of losing data silently.
namespace composer::step
{
struct Event
{
    bool on = true;
    int pitch = 60, velocity = 100;
    bool operator==(const Event&) const = default;
};

class Queue
{
public:
    static constexpr int capacity = 256;

    // MIDI thread.
    bool push(const Event& event) noexcept
    {
        const auto scope = fifo.write(1);
        if (scope.blockSize1 + scope.blockSize2 == 0) { overflow.store(true, std::memory_order_relaxed); return false; }
        buffer[static_cast<size_t>(scope.blockSize1 > 0 ? scope.startIndex1 : scope.startIndex2)] = event;
        return true;
    }

    // Message thread: every queued event in arrival order; `missed` is set (and cleared here) after an overflow.
    std::vector<Event> pop(bool& missed)
    {
        missed = overflow.exchange(false, std::memory_order_relaxed);
        std::vector<Event> events;
        const auto ready = fifo.getNumReady();
        if (ready == 0) return events;
        events.reserve(static_cast<size_t>(ready));
        const auto scope = fifo.read(ready);
        for (int i = 0; i < scope.blockSize1; ++i) events.push_back(buffer[static_cast<size_t>(scope.startIndex1 + i)]);
        for (int i = 0; i < scope.blockSize2; ++i) events.push_back(buffer[static_cast<size_t>(scope.startIndex2 + i)]);
        return events;
    }

private:
    juce::AbstractFifo fifo { capacity };
    std::array<Event, capacity> buffer {};
    std::atomic<bool> overflow { false };
};
}
