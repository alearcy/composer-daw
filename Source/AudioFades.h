#pragma once
#include <atomic>

// D70: the anti-click edge fade of Settings › Editing. Also included by the build-local Tracktion playback TU
// (cmake/TracktionMidiSafety.cmake), where createFadeNodeForClip reads it while building the graph of a
// playback or a render; the message thread sets it and rebuilds the graph. Never in the document.
namespace composer::audioFades
{
inline std::atomic<bool> antiClick { false };
inline constexpr double antiClickSeconds = 0.005;
inline constexpr auto settingKey = "antiClickAudioFades"; // the engine's property storage

// The fade an audio part edge plays: the drawn one, or the anti-click fade where none is drawn.
template <typename Duration>
Duration played(Duration drawn) noexcept
{
    return antiClick.load(std::memory_order_relaxed) && drawn.inSeconds() <= 0.0 ? Duration::fromSeconds(antiClickSeconds) : drawn;
}
}
