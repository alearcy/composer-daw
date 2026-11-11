#pragma once
#include "AutomationMenu.h"
#include "ProjectSession.h"
#include "TrackStateButton.h"
#include "ComposerTheme.h"
#include "AutomationControls.h"
#include <ComposerStyle.h>

namespace composer
{
// Readouts shared by the D25 strip and the D56 mixer.
namespace channelText
{
// One decimal place without a negative zero: a channel at unity reads "0.0 dB".
inline juce::String dbText(double db, double floorDb = -100.0)
{
    if (db <= floorDb) return "-inf dB";
    return juce::String(std::abs(db) < 0.05 ? 0.0 : db, 1) + " dB";
}
// Width reads as a percentage: 0% mono, 100% unchanged stereo.
inline juce::String widthText(double width) { return juce::String(juce::roundToInt(width * 100.0)) + "%"; }
inline juce::String panText(double pan)
{
    if (std::abs(pan) < 0.005) return "C";
    return (pan < 0 ? "L" : "R") + juce::String(juce::roundToInt(std::abs(pan) * 100.0));
}
}

// A mixer strip's own colour (its background and name box): a track's colour, or a bus folder's
// colour on its bus. Other channels have none and keep their role accent.
inline std::optional<juce::Colour> channelColour(const ProjectSession& session, const juce::ValueTree& channel)
{
    const auto role = session.role(channel);
    if (role == ProjectSession::TrackRole::hybrid && session.trackHasColour(channel)) return session.trackColour(channel);
    if (role == ProjectSession::TrackRole::bus)
        for (const auto& folder : session.folders())
            if (folder.bus == channel && folder.colour.getAlpha() > 0) return folder.colour;
    return std::nullopt;
}

// D25: the selected channel's complete strip, placed left of the sequencer and independent of
// the fixed arrangement header column and of the piano-roll note inspector.
//
// The strip is a view of the Tracktion channel, never a parallel model: names, roles, insert
// chains, sends, output, trim, pan, fader, mute/solo and meters are all read from and written to
// the session. Only the display ballistics (peak decay, hold, clip latch) live here.
//
// Controls are pointer-only on purpose: hover and active states carry the feedback, and every
// strip operation stays reachable through the shared command registry for keyboard users.
class ChannelStrip final : public juce::Component, private juce::Timer, private juce::AsyncUpdater
{
public:
    explicit ChannelStrip(ProjectSession&);
    ~ChannelStrip() override;
    void paint(juce::Graphics&) override;
    void resized() override;
    // Rebuilds the strip for the current selection. Cheap and idempotent; a drag keeps its control.
    void refresh();
    int timeOffsetTop() const { return timeOffset.getY(); }
    void editTimeOffset() { timeOffset.showTextBox(); }
    void setTimeOffsetHint(const juce::String& binding)
    { timeOffset.setTooltip("Track time offset" + (binding.isEmpty() ? binding : " (" + binding + ")") + ". Negative plays earlier, positive later. Double-click or Option-click resets to zero."); }
    // Content height for the scrolling host; the strip itself never clips a section away.
    int preferredHeight() const { return contentHeight; }
    juce::String selectedChannelName() const;
    bool showsEmptyState() const;
    // Read-only description of the rendered headings and control count.
    juce::StringArray sectionTitles() const;
    int controlCount() const;

    std::function<void()> onInputMenu, onInstrumentMenu, onSendsMenu, onOutputMenu;
    std::function<void()> onNewSend; // create an FX return with an effect and send into it
    std::function<void(int)> onEffectMenu;      // -1: add an insert; otherwise that slot
    std::function<void(int)> onEffectOpen;      // left click on an insert slot: open its editor
    std::function<void()> onInstrumentBypass;   // power glyph on the FX 1 instrument slot
    std::function<void(int)> onEffectBypass;    // slot
    std::function<void(int, int)> onEffectMove; // slot, delta
    std::function<void(const juce::Result&)> onResult;
    std::function<void()> onChanged;
    // D62: the mode chip was pressed; the host shows the mode menu there.
    std::function<void(const juce::ValueTree&, juce::Component&)> onAutomationModeMenu;
    // D66: the Record row was pressed; the host shows the track record-mode menu there.
    std::function<void(const juce::ValueTree&, juce::Component&)> onRecordModeMenu;
    // D61: live bindings for the automation menus.
    std::function<juce::String(int)> commandShortcut;
    void showAutomationMenu(const juce::String& key, juce::Component& anchor);
    // Asks the host to re-run its layout when a rebuild changed the strip's content height.
    std::function<void()> onLayoutChanged;

    // Small power-glyph toggle that replaces the wordy bypass button on insert rows.
    class PowerButton final : public juce::Button
    {
    public:
        explicit PowerButton(const juce::String& accessibleName);
        void paintButton(juce::Graphics&, bool over, bool down) override;
        // Set when the glyph sits inside a control that fills with accent while on (D60 MONITOR).
        bool onAccentFill = false;
        // The glyph alone, for surfaces that paint their rows instead of hosting buttons (D60).
        static void paintGlyph(juce::Graphics&, juce::Rectangle<float> area, bool on, bool enabled, bool over);
    private:
        static void strokeGlyph(juce::Graphics&, juce::Rectangle<float> area, juce::Colour);
    };

    // A send's pre/post-fader switch as a glyph (toggle on = pre-fader): the tap branches above the
    // fader cap for pre, below it for post. Narrow enough for the mixer's send rows.
    class TapButton final : public juce::Button
    {
    public:
        explicit TapButton(const juce::String& accessibleName);
        void paintButton(juce::Graphics&, bool over, bool down) override;
        void setPreFader(bool pre);
    };

    // The level meter mapped onto the fader's own law, so 0 dB on the cap meets 0 dB on the meter.
    static float faderFraction(juce::Slider& fader, float meterFraction);
    static float faderFractionForDb(juce::Slider& fader, double db)
    { return static_cast<float>(fader.valueToProportionOfLength(db)); }

    // An insert slot opens its editor on a left click; the full menu stays on the right button.
    class SlotButton final : public juce::TextButton
    {
    public:
        using juce::TextButton::TextButton;
        // A left click runs the normal button action (open the editor); this adds the menu.
        std::function<void()> onMenu;
        void mouseUp(const juce::MouseEvent&) override;
    };

    // Width knob drawn by the kit as a fan that opens with the stereo image.
    class WidthKnob : public juce::Slider
    {
    public:
        WidthKnob();
        void paint(juce::Graphics&) override;

    private:
        void easeTowardValue();
        float shown = 1.0f;
        juce::VBlankAttachment vblank { this, [this] { easeTowardValue(); } };
    };


private:
    enum class BlockKind { heading, control, fader };
    struct Column
    {
        juce::Component* component = nullptr;
        int width = 0; // 0 = share the remaining width
    };
    struct Block
    {
        BlockKind kind = BlockKind::control;
        juce::String heading;
        std::array<Column, 5> columns {};
        int height = 24, gapAfter = 4;
        bool centred = false; // columns grouped in the middle of the strip
    };

    void timerCallback() override;
    void handleAsyncUpdate() override { refresh(); }
    // Host refreshes may rebuild this component, so a control never rebuilds itself while its
    // own click handler is still on the stack; the view converges on the next message instead.
    void notifyChanged();
    bool inControlCallback = false;
    void rebuild();
    void layoutContent();
    void applyTrim();
    void pushPluginLatency(int slot);
    void applyPan();
    void applyWidth();
    void applyFader();
    void syncMode();
    bool gestureActive() const;
    juce::String modelSignature() const;
    void showEmptyState(bool);
    // Every strip control is pointer-only; the command registry owns keyboard operation.
    void makePointerOnly(juce::Component&);
    juce::TextButton& addButton(const juce::String& text, const juce::String& description, std::function<void()> action);
    // Active slots carry the content colour; inactive or bypassed slots stay on the field colour.
    void styleSlot(juce::TextButton&, bool active, bool muted = false);
    automationMenu::WithMenu<juce::Slider>& addKnob(const juce::String& name, const juce::String& description, double minimum, double maximum,
                          double value, std::function<void(double)> action);
    void pushHeading(const juce::String&);
    void pushControl(juce::Component&, int height = 24, int gapAfter = 4);
    // Columns are laid out left to right: a fixed width keeps its size, 0 shares the remainder.
    void pushRow(std::initializer_list<Column>, int height = 24, int gapAfter = 4, bool centred = false);
public:
    // The dB ticks beside a level meter; the mixer puts the labels on the meter's left.
    // `fraction` maps dB to the meter's height; the mixer passes its fader law so both agree.
    static void paintMeterScale(juce::Graphics&, juce::Rectangle<int> meter, bool labelsLeft = false,
                                const std::function<float(double)>& fraction = {});
private:

    ProjectSession& session;
    juce::Label nameLabel, emptyLabel, trimValue, panValue, widthValue, faderValue;
    juce::Slider trimKnob, timeOffset;
    // D61: pan, fader, width and send levels open their automation menu on a right click.
    automationMenu::WithMenu<juce::Slider> panKnob, faderSlider;
    juce::Label chainLatency, pdcWait;
    automationMenu::WithMenu<WidthKnob> widthKnob;
    MuteSoloButton muteButton { false }, soloButton { true };
    AutomationModeChip modeChip;
    juce::TextButton monoButton { "MONO" };
    juce::TextButton outputButton { "Output" };
    TrackStateButton armButton { TrackStateButton::Kind::record }, monitorButton { TrackStateButton::Kind::monitor };
    std::vector<std::unique_ptr<juce::Component>> owned;
    std::vector<Block> blocks;
    std::vector<std::pair<juce::String, int>> headingRows;
    juce::Rectangle<int> meterArea;
    int contentHeight = 0;
    juce::ValueTree target;
    juce::String renderedSignature, renderedName;
    bool empty = true;
    // Display ballistics only; the session supplies raw dB peaks.
    ProjectSession::MeterBallistics ballistics;
    int clipTicks = 0;
    int tick = 0;
};
}
