#pragma once
#include "ComposerTheme.h"
#include "ProjectSession.h"

namespace composer
{
// D78: the global Transpose lane under the Chords lane, in the arrangement's sticky header (mockup board 1). Each
// event is a 2-pixel accent edge with its offset and the sounding key; non-zero ranges are tinted. Events are
// point events like scale changes: Select clicks and drags, Draw clicks to add one carrying the offset in force,
// Erase removes what it crosses, a double-click opens the value-slider call-out (board 2). Every gesture is
// written once on mouse up, so it is one undo step.
class TransposeLane final : public juce::Component, public juce::SettableTooltipClient
{
public:
    enum class Tool { select, draw, erase };
    TransposeLane(ProjectSession&, double pixelsPerBeat);
    ~TransposeLane() override;
    int totalHeight() const;
    void setView(int labelWidth, int viewX, double axisOffset = 0);
    void setScale(double pixelsPerBeat);
    void setPlayhead(double beat);
    void setTool(Tool);
    void setToolCursor(juce::MouseCursor cursor) { toolCursor = std::move(cursor); }
    void refresh();
    const std::vector<int>& selectedEvents() const { return selection; }
    void select(std::vector<int> ids);
    // The events as drawn now: the live preview during a gesture, else the model.
    std::vector<transpose::Event> shown() const;
    // Registry actions.
    void addAtPlayhead();
    void editSelected();
    void nudge(int delta);
    void deleteSelection();
    void toggleCollapsed();
    void toggleShown();
    void copySelection(bool cut);
    void duplicateSelection();
    void pasteAtPlayhead();
    bool canPaste() const { return !clipboard.empty(); }
    void openEditor(int id);
    // Board 2's call-out content for one event (also rendered for the UI library).
    static std::unique_ptr<juce::Component> makeEditor(ProjectSession&, const transpose::Event&, int bar);
    bool editorOpen() const { return callout != nullptr; }
    // The notes of following MIDI tracks out of 0–127 in the visible range (the header's warning).
    int outOfRangeShown() const { return outOfRange; }

    std::function<void()> onChanged, onLayout;
    std::function<void(juce::String)> onError;
    std::function<bool(const juce::KeyPress&)> onCommandKey;
    std::function<juce::String(int)> commandShortcut;
    std::function<void(int)> onCommand;

    void paint(juce::Graphics&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    friend struct TranspositionChecks;
    enum class Gesture { none, move, erase, resizeLane };
    static constexpr int edgeGrab = 4;
    juce::Rectangle<int> eventRow() const;
    juce::Rectangle<float> boundsOf(const transpose::Event&) const;
    std::optional<transpose::Event> eventAt(juce::Point<float>) const;
    float xOf(double beat) const { return static_cast<float>(labelWidth + beat * scale - axisOffset); }
    double beatOf(float x) const { return std::max(0.0, (x - labelWidth + axisOffset) / scale); }
    double snap(double beat, bool bypass) const { return std::max(0.0, bypass ? beat : session.snapToGrid(beat, scale)); }
    bool inHeader(juce::Point<float> p) const { return p.x < viewX + labelWidth; }
    juce::String keyText(const transpose::Event&) const;
    void countOutOfRange();
    void commit(const juce::Result&);
    void cancelGesture();
    void addAt(double beat);
    void showEventMenu(juce::Point<int> screen);
    void showEmptyMenu(double beat, juce::Point<int> screen);
    void showHeaderMenu(juce::Point<int> screen);
    void addMenuItem(juce::PopupMenu&, int id, const juce::String& text, bool enabled = true, bool ticked = false) const;

    ProjectSession& session;
    double scale;
    int labelWidth = 320, viewX = 0;
    double axisOffset = 0;
    double playheadBeat = 0;
    Tool tool = Tool::select;
    juce::MouseCursor toolCursor;
    std::vector<int> selection;
    Gesture gesture = Gesture::none;
    juce::Point<float> down, last;
    std::vector<transpose::Event> original;
    std::optional<std::vector<transpose::Event>> preview;
    std::vector<int> erased;
    int grabbed = 0, resizeOriginal = transpose::defaultHeight;
    int outOfRange = 0;
    // Copied events relative to the earliest start.
    std::vector<transpose::Event> clipboard;
    juce::Component::SafePointer<juce::CallOutBox> callout;
};
}
