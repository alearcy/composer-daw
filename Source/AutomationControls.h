#pragma once
#include "ProjectSession.h"
#include "ComposerTheme.h"

// D61: the automation lane's header (name ▾, R, ✕; Region | Track and the value at the playhead)
// and the searchable parameter picker it opens. Both act through callbacks: the arrangement owns
// the commands, the session the model.
namespace composer
{
class AutomationLaneHeader final : public juce::Component
{
public:
    AutomationLaneHeader();
    // Stripe colour, name, read state, Region | Track, value text. A lane under 48 px keeps one row.
    void show(const juce::ValueTree& track, const juce::String& key, const juce::String& name, juce::Colour stripe,
              bool read, bool hasCurve, bool regionMode, const juce::String& value);
    // D62: a writing lane's value is drawn in danger.
    void setValue(const juce::String&, bool writing = false);
    void setShortcuts(const juce::String& read, const juce::String& hide, const juce::String& mode = {});
    juce::ValueTree track;
    juce::String key;
    std::function<void()> onPicker, onRead, onHide, onFocus;
    // D61.2: a press on Region (true) or Track (false).
    std::function<void(bool region)> onMode;
    std::function<void(juce::Point<int> screen)> onMenu;
    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
private:
    // The board: the parameter name is flat text with ▾, ✕ a bare glyph; neither draws a button body.
    struct FlatButton final : juce::Button
    {
        explicit FlatButton(bool glyph) : juce::Button({}), close(glyph) {}
        void paintButton(juce::Graphics&, bool over, bool down) override;
        // A right click is the lane's menu, never a click on the name or on ✕.
        void mouseDown(const juce::MouseEvent& e) override
        {
            if (!e.mods.isPopupMenu()) { juce::Button::mouseDown(e); return; }
            if (auto* header = findParentComponentOfClass<AutomationLaneHeader>()) header->mouseDown(e.getEventRelativeTo(header));
        }
        void mouseUp(const juce::MouseEvent& e) override { if (!e.mods.isPopupMenu()) juce::Button::mouseUp(e); }
        bool close;
    };
    juce::Colour stripe;
    FlatButton name { false }, hide { true };
    juce::TextButton read { "R" }, region { "Region" }, trackMode { "Track" };
    juce::Label value;
};

// D62: a channel's automation mode chip (track header, mixer strip, inspector). A click asks the owner
// for the mode menu; the kit paints it.
class AutomationModeChip final : public juce::Button
{
public:
    AutomationModeChip() : juce::Button("Automation mode") { setWantsKeyboardFocus(true); }
    void show(tracktion::AutomationMode mode, bool writing, bool readOn, const juce::String& shortcut = {})
    {
        const auto look = static_cast<style::AutomationModeLook>(static_cast<int>(mode));
        const auto name = ProjectSession::automationModeName(mode);
        setTitle("Automation mode " + name + (writing ? ", writing" : ""));
        setTooltip("Automation mode: " + name + (readOn ? juce::String() : juce::String(" (automation read is off)"))
                   + (shortcut.isNotEmpty() ? " (" + shortcut + ")" : juce::String()));
        if (look == current && writing == writingNow && readOn == read) return;
        current = look; writingNow = writing; read = readOn;
        repaint();
    }
    tracktion::AutomationMode mode() const { return static_cast<tracktion::AutomationMode>(static_cast<int>(current)); }
    bool writing() const { return writingNow; }
    void paintButton(juce::Graphics& g, bool over, bool) override
    { style::paintAutomationModeChip(g, getLocalBounds(), current, writingNow, read && isEnabled(), over, style::showsFocusRing(*this)); }
    // The word, ▾ and the writing dot at this height.
    static constexpr int width = 58;
private:
    style::AutomationModeLook current = style::AutomationModeLook::read;
    bool writingNow = false, read = true;
};

class AutomationPicker final : public juce::Component, private juce::ListBoxModel
{
public:
    AutomationPicker(std::vector<ProjectSession::AutomationTarget>, const juce::String& lastTouched);
    std::function<void(const juce::String& key)> onChoose;
    void resized() override;
    void paint(juce::Graphics&) override;
    bool keyPressed(const juce::KeyPress&) override;
    // For checks: the rows the search currently shows (group captions start with "#").
    juce::StringArray visibleRows() const;
    void setSearch(const juce::String&);
    void choose(int row);
private:
    struct Row { bool caption = false; juce::String text, key; bool automated = false; };
    int getNumRows() override { return static_cast<int>(rows.size()); }
    void paintListBoxItem(int row, juce::Graphics&, int width, int height, bool selected) override;
    void listBoxItemClicked(int row, const juce::MouseEvent&) override { choose(row); }
    void returnKeyPressed(int row) override { choose(row); }
    void filter();
    std::vector<ProjectSession::AutomationTarget> targets;
    juce::String lastTouchedKey;
    std::vector<Row> rows;
    juce::TextEditor search;
    juce::ListBox list { "Parameters", this };
    juce::TextButton lastTouched;
};

// Double-click on a point: its value (in the parameter's units) and position (bars), Return applies.
class AutomationPointEditor final : public juce::Component
{
public:
    AutomationPointEditor(const juce::String& value, const juce::String& position);
    std::function<bool(const juce::String& value, const juce::String& position)> onCommit;
    void resized() override;
    void paint(juce::Graphics&) override;
    juce::TextEditor value, position;
private:
    juce::Label valueCaption { {}, "Value" }, positionCaption { {}, "At" };
    void commit();
};

// D61.3, the board's tool row: "Shape: Sine · Grid ▾", a field button beside the Shape tool. Its menu lists the
// six shapes and the periods (Grid, Bar … 1/16, Triplet) with their live bindings; a choice goes to onCommand
// with the registry command's ID.
class ShapeMenuButton final : public juce::TextButton
{
public:
    ShapeMenuButton();
    // Reads the current shape and period.
    void update();
    std::function<void(int command)> onCommand;
    std::function<juce::String(int command)> shortcut;
    juce::PopupMenu menu() const;
private:
    void clicked() override;
};
}
