#pragma once
#include "ComposerTheme.h"

namespace composer
{
// Record, MIDI-monitor and (D49) inline note editing affordance shared by the arrangement track header and the D25 channel
// strip, so both surfaces show the same icon, the same hit target and the same on/off language.
// Only state colour changes with the toggle; the glyph never does.
class TrackStateButton final : public juce::TextButton
{
public:
    enum class Kind { record, monitor, notes };

    explicit TrackStateButton(Kind kindToUse) : iconKind(kindToUse) {}

    Kind kind() const { return iconKind; }
    // A recording take fills the record dot; armed without transport keeps the ring.
    void setCapturing(bool value)
    {
        if (capturing == value) return;
        capturing = value;
        repaint();
    }
    bool isCapturing() const { return capturing; }

    void paintButton(juce::Graphics& g, bool over, bool down) override
    {
        const auto rect = getLocalBounds().toFloat().reduced(1);
        const auto fill = getToggleState() ? (iconKind == Kind::record ? palette::selection : palette::accent)
                                           : (over || down ? palette::field.brighter(0.08f) : palette::surface);
        g.setColour(fill);
        g.fillRoundedRectangle(rect, 3);
        g.setColour((getToggleState() ? foregroundOn(fill) : palette::text)
                        .withAlpha(isEnabled() ? 1.0f : 0.35f));
        const auto cx = rect.getCentreX(), cy = rect.getCentreY();
        if (iconKind == Kind::record)
        {
            g.drawEllipse(cx - 7, cy - 7, 14, 14, 1);
            if (capturing) g.fillRect(cx - 4, cy - 4, 8.0f, 8.0f);
            else if (getToggleState()) g.fillEllipse(cx - 4, cy - 4, 8, 8);
            else g.drawEllipse(cx - 3, cy - 3, 6, 6, 1);
        }
        else if (iconKind == Kind::notes)
        {
            // Three staggered note bars: a miniature piano roll.
            g.fillRect(cx - 7, cy + 2, 6.0f, 2.0f);
            g.fillRect(cx - 2, cy - 2, 5.0f, 2.0f);
            g.fillRect(cx + 2, cy - 6, 5.0f, 2.0f);
        }
        else
        {
            juce::Path speaker;
            speaker.startNewSubPath(cx - 7, cy - 3); speaker.lineTo(cx - 4, cy - 3);
            speaker.lineTo(cx, cy - 6); speaker.lineTo(cx, cy + 6);
            speaker.lineTo(cx - 4, cy + 3); speaker.lineTo(cx - 7, cy + 3); speaker.closeSubPath();
            g.fillPath(speaker);
            if (getToggleState())
            {
                juce::Path wave;
                wave.startNewSubPath(cx + 3, cy - 5); wave.quadraticTo(cx + 8, cy, cx + 3, cy + 5);
                g.strokePath(wave, juce::PathStrokeType(1.5f));
            }
            else g.drawLine(cx + 3, cy - 4, cx + 7, cy + 4, 1.5f);
        }
        if (hasKeyboardFocus(true)) { g.setColour(palette::accent); g.drawRect(getLocalBounds(), 1); }
    }

private:
    Kind iconKind;
    bool capturing = false;
};

// Mute and solo are the same two lamps everywhere: mute reads oxblood, solo reads yellow.
// The shared paint keeps the arrangement header and the channel strip identical, including the
// dark label that a bright solo lamp needs.
class MuteSoloButton : public juce::TextButton
{
public:
    explicit MuteSoloButton(bool isSolo) : solo(isSolo)
    {
        juce::TextButton::setButtonText(solo ? "S" : "M");
        setClickingTogglesState(true);
        setColour(juce::TextButton::buttonOnColourId, onColour(solo));
        setTooltip(solo ? "Solo this channel" : "Mute this channel");
    }

    static juce::Colour onColour(bool forSolo) { return forSolo ? style::colours::solo : style::colours::oxblood; }
    bool isSolo() const { return solo; }

    void paintButton(juce::Graphics& g, bool over, bool down) override
    {
        getLookAndFeel().drawButtonBackground(g, *this, palette::field, over, down);
        const auto colour = getToggleState() ? foregroundOn(onColour(solo))
                                            : palette::text.withAlpha(isEnabled() ? 1.0f : 0.4f);
        g.setColour(colour);
        g.setFont(style::font(style::metrics::small));
        g.drawText(getButtonText(), getLocalBounds(), juce::Justification::centred, false);
        // Underlining removed for muted/solo state
        if (hasKeyboardFocus(true)) { g.setColour(palette::accent); g.drawRect(getLocalBounds(), 1); }
    }

private:
    bool solo;
};
}
