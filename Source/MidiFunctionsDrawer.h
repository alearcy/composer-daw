#pragma once
#include "ComposerTheme.h"
#include "ProjectSession.h"
#include <array>

namespace composer
{
// D102: the MIDI functions drawer at the left of the MIDI editor. It owns the parameters (an
// application setting, kept as JSON by the session) and reports changes; the host turns them into
// session previews, applies, cancels and the status line. Collapsed, it is a 24-pixel rail.
class MidiFunctionsDrawer final : public juce::Component
{
public:
    using Function = ProjectSession::MidiFunction;
    static constexpr int expandedWidth = 232, railWidth = 24;

    struct Settings
    {
        midifn::QuantizeSettings quantize;
        bool quantizeFollowsSnap = true;
        midifn::HumanizeSettings humanize;
        midifn::TransposeSettings transpose;
        midifn::OperatorSettings noteOperator;
        midifn::StrumSettings strum;
        chord::ScaleDirection scaleDirection = chord::ScaleDirection::nearest;
        // Indexed by MidiFunction (Scale quantize, appended, shows after Transpose).
        std::array<bool, 7> open { true, false, false, false, false, false, false };
        bool collapsed = false;
        bool operator==(const Settings&) const = default;
    };
    static juce::String toJson(const Settings&);
    static Settings fromJson(const juce::String&);

    MidiFunctionsDrawer();
    ~MidiFunctionsDrawer() override;

    void setSettings(const Settings&);
    const Settings& settings() const { return value; }
    void setTarget(const juce::String& text, bool any);
    void setPreview(std::optional<Function>);
    std::optional<Function> preview() const { return pending; }
    // A cancelled preview puts that function's values back as they were when it began (the values
    // seen while no preview was pending), Random's seed and the Legato overlap included.
    void restore(Function);
    // The tool row's grid, shown by "Snap (…)" when Quantize follows it.
    void setSnapName(const juce::String&);
    // Scale quantize's readout: "3 of 14 notes outside the scale".
    void setScaleReadout(const juce::String&);
    // Tooltips with the live binding of the MIDI functions command.
    void setCollapseHint(const juce::String& tooltip);
    int preferredWidth() const { return value.collapsed ? railWidth : expandedWidth; }
    juce::int64 seed() const { return randomSeed; }
    // D47: the Legato overlap is the session's application setting; the drawer shows and edits it.
    void setLegatoOverlap(int ticks);
    std::function<void(int)> onLegatoOverlap;

    std::function<void(Function)> onChanged, onApply;
    std::function<void()> onCancel, onToggleCollapsed, onSettingsChanged;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseUp(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    friend struct MidiFunctionChecks;
    struct Body;
    struct SectionHeader;
    struct CurveStrip;
    void changed(Function);
    // Checks reach the controls through these.
    juce::Slider& strengthControl();
    juce::Button& applyButton(size_t section);
    juce::Button& cancelButton(size_t section);
    bool toggleSection(size_t section);      // clicks the header; returns the new open state
    bool sectionShownOpen(size_t section) const; // what the header paints
    void refreshControls();
    void settle();
    Settings value, settled;
    std::optional<Function> pending;
    juce::String targetText = "Nothing to process", snapName = "Snap", scaleReadout;
    bool targetAny = false;
    int legatoOverlap = 0;
    juce::int64 randomSeed = 1, settledSeed = 1;
    int settledOverlap = 0;
    std::unique_ptr<Body> body;
    juce::Viewport viewport;
    std::unique_ptr<juce::Button> expandButton;
};
}
