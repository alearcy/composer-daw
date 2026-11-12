#pragma once
#include "ComposerTheme.h"
#include "ProjectSession.h"

namespace composer
{
// D06.1: the global Chords lane under the marker lanes, in the arrangement's sticky header. A thin
// scale row (key changes) sits over the chord row. Chords are drawn and resized like parts; every
// gesture is written once on mouse up, so it is one undo step.
class ChordLane final : public juce::Component, private juce::Timer
{
public:
    enum class Tool { select, draw, erase };
    ChordLane(ProjectSession&, double pixelsPerBeat);
    ~ChordLane() override;
    int totalHeight() const;
    void setView(int labelWidth, int viewX);
    void setScale(double pixelsPerBeat);
    void setPlayhead(double beat);
    void setTool(Tool);
    void setToolCursor(juce::MouseCursor cursor) { toolCursor = std::move(cursor); }
    void refresh();
    const std::vector<int>& selectedChords() const { return selection; }
    void select(std::vector<int> ids);
    // The chords as drawn now: the live preview during a gesture, else the model.
    std::vector<chord::Event> shown() const;
    // Registry actions.
    void addAtPlayhead();
    void editSelected();
    void deleteSelection();
    void addScaleChangeAtPlayhead();
    void toggleArm();
    void toggleCollapsed();
    void toggleShown();
    void copySelection(bool cut);
    void duplicateSelection();
    void pasteAtPlayhead();
    bool canPaste() const { return !clipboard.empty(); }
    // Opens the chord editor on a chord; drawing never opens it.
    void openEditor(int chordId);
    // Writes a new chord over the range (the chord played now, else the tonic) and selects it.
    void addChordAt(double start, double end);
    bool editorOpen() const;
    // The label a chord shows: name spelled by the scale at its start, and its numeral.
    juce::String nameOf(const chord::Event&) const;
    juce::String numeralOf(const chord::Event&) const;

    std::function<void()> onChanged, onLayout, onPreview;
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
    friend struct ChordChecks;
    enum class Gesture { none, create, move, resizeStart, resizeEnd, erase, resizeLane, moveScale };
    static constexpr int scaleRowHeight = 15, edgeGrab = 4;
    juce::Rectangle<int> chordRow() const;
    juce::Rectangle<int> scaleRow() const;
    juce::Rectangle<float> boundsOf(const chord::Event&) const;
    std::optional<chord::Event> chordAt(juce::Point<float>) const;
    std::optional<chord::ScaleEvent> scaleChangeAt(juce::Point<float>) const;
    juce::Rectangle<int> armButton() const;
    juce::Rectangle<int> playedBox() const;
    float xOf(double beat) const { return static_cast<float>(labelWidth + beat * scale); }
    double beatOf(float x) const { return std::max(0.0, (x - labelWidth) / scale); }
    double snap(double beat, bool bypass) const { return std::max(0.0, bypass ? beat : session.snapToGrid(beat, scale)); }
    bool inHeader(juce::Point<float> p) const { return p.x < viewX + labelWidth; }
    chord::Chord defaultChordAt(double beat) const;
    void commit(const juce::Result&);
    void cancelGesture();
    void timerCallback() override;
    // `chordStart`: the clicked chord's start, where Add Scale Change Here puts the change.
    void showChordMenu(double chordStart, juce::Point<int> screen);
    void showEmptyMenu(double beat, juce::Point<int> screen);
    void showScaleMenu(const chord::ScaleEvent&, juce::Point<int> screen);
    void showHeaderMenu(juce::Point<int> screen);
    void addMenuItem(juce::PopupMenu&, int id, const juce::String& text, bool enabled = true, bool ticked = false) const;

    ProjectSession& session;
    double scale;
    int labelWidth = 260, viewX = 0;
    double playheadBeat = 0;
    Tool tool = Tool::select;
    juce::MouseCursor toolCursor;
    std::vector<int> selection;
    Gesture gesture = Gesture::none;
    juce::Point<float> down, last;
    std::vector<chord::Event> original;
    std::optional<std::vector<chord::Event>> preview;
    std::optional<chord::ScaleEvent> movedScale;
    std::vector<int> erased;
    int grabbed = 0, resizeOriginal = chord::defaultHeight;
    juce::String played; // the name on the Played display, refreshed by the timer
    // Copied chords relative to the earliest start, and the span they cover.
    std::vector<chord::Event> clipboard;
    double clipboardLength = 0;
    juce::Component::SafePointer<juce::CallOutBox> callout;
    void launchEditor(const chord::Chord&, double start, juce::String heading, std::function<void(const chord::Chord&)> commitChord);
};
}
