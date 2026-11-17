#pragma once
#include <juce_core/juce_core.h>
#include <array>
#include <cmath>
#include <cstdint>
#include <optional>

// D75: how a stretched or warped audio part sounds. Stored by name (never by number) on a part, a track or the
// project; a part or track without one is Auto and follows the level above. Shared by the session, the renderer
// (AudioQuantise.cpp) and the menus.
namespace composer::stretch
{
enum class Mode : std::uint8_t { polyphonic, rhythmic, light, tape };
inline constexpr std::array<Mode, 4> modes { Mode::polyphonic, Mode::rhythmic, Mode::light, Mode::tape };
inline constexpr Mode projectDefault = Mode::polyphonic; // what D71 and D73 played before D75

inline juce::String idOf(Mode mode)
{
    switch (mode)
    {
        case Mode::rhythmic: return "rhythmic";
        case Mode::light: return "light";
        case Mode::tape: return "tape";
        case Mode::polyphonic: break;
    }
    return "polyphonic";
}
inline std::optional<Mode> fromId(const juce::String& id)
{
    for (const auto mode : modes)
        if (idOf(mode) == id) return mode;
    return std::nullopt;
}
inline juce::String nameOf(Mode mode)
{
    switch (mode)
    {
        case Mode::rhythmic: return "Rhythmic";
        case Mode::light: return "Light";
        case Mode::tape: return "Tape";
        case Mode::polyphonic: break;
    }
    return "Polyphonic";
}
// The engine and its trade-off, for tooltips and the drawer's engine line.
inline juce::String engineOf(Mode mode)
{
    switch (mode)
    {
        case Mode::rhythmic: return "Signalsmith Stretch with each attack kept from the file";
        case Mode::light: return "Signalsmith Stretch, cheaper preset";
        case Mode::tape: return "Resampling: speed and pitch change together";
        case Mode::polyphonic: break;
    }
    return "Signalsmith Stretch, default quality";
}
inline juce::String tooltipOf(Mode mode)
{
    switch (mode)
    {
        case Mode::rhythmic: return juce::String::fromUTF8("Rhythmic — Signalsmith Stretch, attacks kept from the file. Keeps attacks tight; "
                                                           "notes between attacks stretch as Polyphonic.");
        case Mode::light: return juce::String::fromUTF8("Light — Signalsmith Stretch, cheaper preset. Lower CPU and faster preparing; "
                                                        "slightly less smooth.");
        case Mode::tape: return juce::String::fromUTF8("Tape — resampling. Speed and pitch change together, as a tape or a sampler; "
                                                       "warp markers change the pitch between them. A Slice gap is closed as Polyphonic.");
        case Mode::polyphonic: break;
    }
    return juce::String::fromUTF8("Polyphonic — Signalsmith Stretch, default quality. For orchestra, pads, mixes and piano.");
}
// Tape: the pitch change of playing at `ratio` (2 = twice as long, an octave lower), in semitones.
inline double tapeSemitones(double ratio) { return ratio > 0 ? -12.0 * std::log2(ratio) : 0.0; }
}
