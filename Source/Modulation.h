#pragma once
#include <tracktion_engine/tracktion_engine.h>
#include <cmath>

// D59.4 modulation: a native modulator node (LFO, Envelope, Pump) is a Plugin that also acts as a
// Tracktion modifier source. An assignment is a COMPOSERMOD child of the target parameter's modifier
// state (source = the node's itemID, value = the bipolar amount, -1..1 of the target's range), so it
// saves, undoes and sums like Tracktion's own modifiers: base + every source, clamped to the range.
// The build-local Tracktion TU (cmake/TracktionMidiSafety.cmake) teaches AutomatableParameter this type.
namespace composer::modulation
{
inline const juce::Identifier assignmentType { "COMPOSERMOD" };
inline constexpr const char* curveProperty = "composerCurve";   // ProjectSession::MacroCurve order
inline constexpr const char* invertProperty = "composerInvert";

// The macro curves (linear, equal power, exponential, logarithmic, step) on 0..1.
inline float shape(float x, int curve) noexcept
{
    x = std::fmin(1.0f, std::fmax(0.0f, x));
    switch (curve)
    {
        case 1: return std::sin(x * 1.5707963f);
        case 2: return x * x;
        case 3: return 1.0f - (1.0f - x) * (1.0f - x);
        case 4: return x < 0.5f ? 0.0f : 1.0f;
        default: return x;
    }
}

// What one assignment adds to the target's normalised value. `output` is -1..1 for a bipolar
// modulator (the LFO), 0..1 for a unipolar one (Envelope, Pump).
inline float contribution(float output, bool bipolar, float amount, int curve, bool invert) noexcept
{
    auto x = bipolar ? output * 0.5f + 0.5f : output;
    if (invert) x = 1.0f - x;
    x = shape(x, curve);
    return amount * (bipolar ? x * 2.0f - 1.0f : x);
}

struct Output : public tracktion::AutomatableParameter::ModifierSource
{
    virtual tracktion::EditItemID modulatorID() const = 0;
    // [[ audio_thread ]] the latest value, written by the node's own processing.
    virtual float modulationValue() const noexcept = 0;
    virtual bool modulationBipolar() const noexcept = 0;
    virtual bool modulationOn() const noexcept = 0;
};
}
