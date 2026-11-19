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
    // D105: axisOffset is the arrangement axis window's left edge in whole-arrangement pixels.
    void setView(int labelWidth, int viewX, double axisOffset = 0);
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
    // D06.2: the chords a write takes: the selection, else the chords inside the loop range.
    std::vector<chord::Event> chordsToWrite() const;
    // Locks (or frees) the selected chords' inversion: a locked chord is written in the explicit
    // inversion of the write settings and the next chord leads from it.
    void toggleLockSelected();
    bool selectionLocked() const;
    // Play via: the instrument track the lane is heard through.
    void setPlayVia(const juce::ValueTree& track);
    void showPlayViaMenu();
    // Chords dragged out of the lane (onto a track or the piano roll) travel as their ids.
    // `grabOffset`: how far (beats) into the earliest dragged chord the pointer grabbed it, so a
    // ghost over a track sits under the chord's own segment, not to the right of the pointer.
    static juce::var dragDescription(const std::vector<int>& ids, double grabOffset = 0);
    static std::vector<int> draggedChords(const juce::var& description);
    static double dragGrabOffset(const juce::var& description);
    // The chip a chord drag shows under the pointer (the chords' names on `field`).
    static juce::ScaledImage dragChip(const juce::String& text);
    // The dragged chords moved so the earliest starts at `beat`.
    static std::vector<chord::Event> movedTo(const ProjectSession&, const std::vector<int>& ids, double beat);
    void resized() override;
    // The label a chord shows: name spelled by the scale at its start, and its numeral.
    juce::String nameOf(const chord::Event&) const;
    juce::String numeralOf(const chord::Event&) const;
    // D78: the scale heard at a beat: "E♭ major (C major +3)" under a transposition, else the written scale's name.
    juce::String soundingScaleName(double beat) const;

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
    // Leaving the lane by this much while moving chords turns the move into a drag to a track or the piano roll.
    static constexpr int dragOutDistance = 10;
    void layoutPlayVia();
    void beginAudition(const chord::Chord&);
    juce::TextButton playViaButton;
    juce::uint32 auditionReleaseAt = 0; // 0: nothing to release
    bool auditionHeld = false;
    static constexpr int scaleRowHeight = 15, edgeGrab = 4;
    juce::Rectangle<int> chordRow() const;
    juce::Rectangle<int> scaleRow() const;
    juce::Rectangle<float> boundsOf(const chord::Event&) const;
    std::optional<chord::Event> chordAt(juce::Point<float>) const;
    std::optional<chord::ScaleEvent> scaleChangeAt(juce::Point<float>) const;
    juce::Rectangle<int> armButton() const;
    juce::Rectangle<int> playedBox() const;
    float xOf(double beat) const { return static_cast<float>(labelWidth + beat * scale - axisOffset); }
    double beatOf(float x) const { return std::max(0.0, (x - labelWidth + axisOffset) / scale); }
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
    double axisOffset = 0;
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
    std::optional<std::vector<chord::Event>> recordingShown; // the take last drawn
    // Copied chords relative to the earliest start, and the span they cover.
    std::vector<chord::Event> clipboard;
    double clipboardLength = 0;
    juce::Component::SafePointer<juce::CallOutBox> callout;
    void launchEditor(const chord::Chord&, double start, juce::String heading, std::function<void(const chord::Chord&)> commitChord);
};
}
