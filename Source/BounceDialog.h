#pragma once
#include "ProjectSession.h"
#include "ComposerTheme.h"
#include <ComposerStyle.h>

// D82 board 1: the Bounce in Place dialog. Destination and signal are raised text buttons side by side (the chosen
// one peacock), the tail a kit value slider. Replace part prints the instrument only, so the other two signals are
// unavailable there and say why; the signal chosen for New track is kept for when it is chosen again. The header's
// right side counts the targets; a line under it names the ones left out. Bounce hands the settings to the owner.
// Message thread only.
namespace composer
{
class BounceDialog final : public juce::Component
{
public:
    using Settings = ProjectSession::BounceSettings;
    // `plan` answers what the settings would bounce (the targets depend on the signal).
    BounceDialog(Settings initial, std::function<ProjectSession::BouncePlan(const Settings&)> plan);
    std::function<void(const Settings&)> onBounce;
    std::function<void()> onCancel;
    std::function<void()> onHeightChanged; // the dialog is as tall as what it shows
    const Settings& settings() const { return current; }
    void setSettings(const Settings&);
    int preferredHeight() const { return height; }
    static constexpr int width = 372;
    // Tests and snapshots.
    juce::TextButton& bounceButton() { return bounce; }
    juce::TextButton& destinationButton(int index) { return destinationButtons[static_cast<size_t>(index)]; }
    juce::TextButton& signalButton(int index) { return signalButtons[static_cast<size_t>(index)]; }
    const juce::String& summaryText() const { return summary; }
    const juce::String& skippedText() const { return skipped; }

    void paint(juce::Graphics&) override;
    void resized() override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    Settings current;
    std::function<ProjectSession::BouncePlan(const Settings&)> planFor;
    std::array<juce::TextButton, 2> destinationButtons;
    std::array<juce::TextButton, 3> signalButtons;
    juce::Slider tail;
    juce::TextButton cancel, bounce;
    juce::String summary, skipped, caption;
    bool sendsNote = false;
    int height = 0;
    juce::Rectangle<int> skippedArea, captionArea, noteArea;
    std::vector<std::pair<juce::String, int>> labels; // label text, y

    void refresh();
};
}
