#pragma once
#include "ProjectSession.h"

namespace composer
{
// Display geometry only; Tracktion remains the note authority.
inline std::vector<juce::Rectangle<float>> notePreview(const std::vector<NoteEdit>& notes,
                                                       double length, juce::Rectangle<float> area)
{
    std::vector<juce::Rectangle<float>> marks;
    if (notes.empty() || length <= 0 || area.isEmpty()) return marks;
    int low = 127, high = 0;
    for (const auto& note : notes)
    {
        low = std::min(low, note.value.pitch);
        high = std::max(high, note.value.pitch);
    }
    const float height = std::min(1.5f, area.getHeight());
    const float span = static_cast<float>(std::max(12, high - low));
    const float centre = (low + high) * 0.5f;
    for (const auto& note : notes)
    {
        const auto& n = note.value;
        if (n.start >= length || n.start + n.duration <= 0 || n.duration <= 0) continue;
        const float x = area.getX() + static_cast<float>(std::max(0.0, n.start) / length) * area.getWidth();
        const float end = area.getX() + static_cast<float>(std::min(length, n.start + n.duration) / length) * area.getWidth();
        const float y = area.getCentreY() - height * 0.5f
            - (n.pitch - centre) / span * (area.getHeight() - height);
        const auto mark = juce::Rectangle<float>(x, y, std::max(1.0f, end - x), height).getIntersection(area);
        if (!mark.isEmpty()) marks.push_back(mark);
    }
    return marks;
}
}
