#pragma once
#include <juce_graphics/juce_graphics.h>

namespace composer
{
inline void drawPlayhead(juce::Graphics& g, float x, float top, float bottom, juce::Colour ink)
{
    g.setColour(juce::Colours::white);
    g.fillRect(x - 1.5f, top + 6, 3.0f, bottom - top - 6);
    g.setColour(ink);
    g.fillRect(x - 0.5f, top + 6, 1.0f, bottom - top - 6);
    juce::Path marker;
    marker.addTriangle(x - 4, top, x + 4, top, x, top + 6);
    g.fillPath(marker);
}
}
