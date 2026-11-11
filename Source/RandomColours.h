#pragma once
#include <juce_graphics/juce_graphics.h>
#include <cmath>
#include <vector>

namespace composer
{
// Distinct random colours in the muted range of the track palette: golden-angle hue steps from a
// random start keep neighbours apart, and the saturation/brightness band keeps labels readable.
inline std::vector<juce::Colour> randomColours(size_t count, juce::Random& random = juce::Random::getSystemRandom())
{
    std::vector<juce::Colour> colours;
    colours.reserve(count);
    auto hue = random.nextFloat();
    for (size_t i = 0; i < count; ++i)
    {
        colours.push_back(juce::Colour::fromHSV(hue, 0.45f + 0.2f * random.nextFloat(), 0.55f + 0.15f * random.nextFloat(), 1.0f));
        hue = std::fmod(hue + 0.381966f, 1.0f);
    }
    return colours;
}
}
