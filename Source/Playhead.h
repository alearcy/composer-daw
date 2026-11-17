#pragma once
#include <juce_graphics/juce_graphics.h>

namespace composer
{
inline void drawPlayhead(juce::Graphics& g, float x, float top, float bottom, juce::Colour ink)
{
    // D105: at sample zoom the playhead can be millions of pixels off-screen; draw nothing then.
    if (const auto clip = g.getClipBounds(); x < static_cast<float>(clip.getX() - 8) || x > static_cast<float>(clip.getRight() + 8)) return;
    g.setColour(juce::Colours::white);
    g.fillRect(x - 1.5f, top + 6, 3.0f, bottom - top - 6);
    g.setColour(ink);
    g.fillRect(x - 0.5f, top + 6, 1.0f, bottom - top - 6);
    juce::Path marker;
    marker.addTriangle(x - 4, top, x + 4, top, x, top + 6);
    g.fillPath(marker);
}
}
