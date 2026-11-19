#pragma once
#include "ComposerTheme.h"

namespace composer
{
// D79 board 2: while a glue renders (the render blocks, running the message loop) this covers the window so it
// takes no input, and shows the status row the board draws: what renders, a filled bar for the known proportion,
// the percentage and Cancel (Escape). Nothing in the project changes until the render is done.
struct GlueRenderBar final : juce::Component
{
    static constexpr int rowHeight = 40;
    GlueRenderBar()
    {
        setTitle("Rendering the glue");
        setInterceptsMouseClicks(true, true);
        setWantsKeyboardFocus(true);
        cancel.setButtonText(juce::String::fromUTF8("Cancel  Esc"));
        cancel.onClick = [this] { cancelled = true; };
        addAndMakeVisible(cancel);
    }
    void setProgress(float value, const juce::String& what)
    {
        progress = juce::jlimit(0.0f, 1.0f, value);
        label = what;
        repaint(row());
    }
    juce::Rectangle<int> row() const { return getLocalBounds().removeFromBottom(rowHeight); }
    void resized() override
    {
        auto area = row().reduced(14, 8);
        area.removeFromLeft(260 + 14 + 240 + 14 + 40 + 14);
        cancel.setBounds(area.removeFromLeft(90));
    }
    void paint(juce::Graphics& g) override
    {
        auto area = row();
        g.setColour(palette::surface);
        g.fillRect(area);
        g.setColour(palette::divider);
        g.fillRect(area.removeFromTop(1));
        area = area.reduced(14, 0);
        g.setFont(style::font(11.0f));
        g.setColour(palette::text);
        g.drawText(label, area.removeFromLeft(260), juce::Justification::centredLeft, true);
        area.removeFromLeft(14);
        const auto track = area.removeFromLeft(240).withSizeKeepingCentre(240, 4).toFloat();
        g.setColour(palette::field);
        g.fillRoundedRectangle(track, 2.0f);
        g.setColour(palette::accent);
        g.fillRoundedRectangle(track.withWidth(track.getWidth() * progress), 2.0f);
        area.removeFromLeft(14);
        g.setColour(palette::secondary);
        g.drawText(juce::String(juce::roundToInt(progress * 100.0f)) + " %", area.removeFromLeft(40), juce::Justification::centredLeft, false);
        area.removeFromLeft(14 + 90 + 14);
        g.drawText("Cancel deletes the file; nothing in the project changed.", area, juce::Justification::centredRight, true);
    }
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::escapeKey) { cancelled = true; return true; }
        return true; // the window takes no other key while rendering
    }
    bool cancelled = false;
private:
    juce::TextButton cancel;
    float progress = 0;
    juce::String label;
};
}
