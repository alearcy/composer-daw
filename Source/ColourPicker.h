#pragma once
#include "ComposerTheme.h"
#include <functional>

namespace composer
{
// UI10: the one colour chooser (tracks, folders, markers, blocks, lanes, articulation rows): a
// preview, then OK applies once (onApply) and Cancel or Escape discards (onCancel). Never a fixed
// swatch list. It lives in the app because JUCE's ColourSelector belongs to juce_gui_extra, which the
// style kit does not link.
class ColourPicker final : public juce::Component
{
public:
    ColourPicker(const juce::String& what, juce::Colour initial)
        : selector(juce::ColourSelector::showColourAtTop | juce::ColourSelector::editableColour
                 | juce::ColourSelector::showSliders | juce::ColourSelector::showColourspace)
    {
        selector.setCurrentColour(initial, juce::dontSendNotification);
        addAndMakeVisible(selector);
        addAndMakeVisible(okButton);
        addAndMakeVisible(cancelButton);
        selector.setTitle(what + " colour picker. Preview here; OK applies one undoable change, Cancel or Escape discards it.");
        okButton.setTitle("Apply " + what.toLowerCase() + " colour");
        cancelButton.setTitle("Cancel " + what.toLowerCase() + " colour change");
        okButton.onClick = [this] { if (onApply) onApply(selector.getCurrentColour()); };
        cancelButton.onClick = [this] { if (onCancel) onCancel(); };
    }
    std::function<void(juce::Colour)> onApply;
    std::function<void()> onCancel;
    void resized() override
    {
        auto area = getLocalBounds().reduced(8);
        selector.setBounds(area.removeFromTop(area.getHeight() - 40));
        auto buttons = area.reduced(0, 4);
        cancelButton.setBounds(buttons.removeFromRight(86));
        buttons.removeFromRight(8);
        okButton.setBounds(buttons.removeFromRight(86));
    }

private:
    juce::ColourSelector selector;
    juce::TextButton okButton { "OK" }, cancelButton { "Cancel" };
};
}
