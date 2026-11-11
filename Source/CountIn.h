#pragma once
#include <atomic>
#include <limits>

// Count-in: while the transport plays the bars before the start position, every output device is
// silent and only the click (summed after this gate) is heard. The message thread sets the edit time
// in seconds where the music starts; the gate in the live playback graph reads it lock-free.
namespace composer::countIn
{
inline std::atomic<double> silenceUntilSeconds { -std::numeric_limits<double>::infinity() };
inline void open() { silenceUntilSeconds.store(-std::numeric_limits<double>::infinity(), std::memory_order_relaxed); }
}
