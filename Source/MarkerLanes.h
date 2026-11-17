#pragma once
#include "ComposerTheme.h"
#include "ProjectSession.h"

namespace composer
{
// D45: the marker lanes under the tempo row. The timeline keeps them in its sticky header; every
// lane paints its header in the track column at the scroll position, like the tempo row. A gesture
// is written once on mouse up, so it is one undo step.
class MarkerLanes final : public juce::Component
{
public:
    enum class Tool { select, draw, erase };
    MarkerLanes(ProjectSession&, double pixelsPerBeat);
    int totalHeight() const;
    // D105: axisOffset is the arrangement axis window's left edge in whole-arrangement pixels.
    void setView(int labelWidth, int viewX, double axisOffset = 0);
    // D48: the arrangement's horizontal zoom.
    void setScale(double pixelsPerBeat);
    void setPlayhead(double beat);
    void setTool(Tool);
    // The arrangement's armed-tool pointer, shown over the lane area like over the track rows.
    void setToolCursor(juce::MouseCursor cursor) { toolCursor = std::move(cursor); }
    // Re-read the model after an outside change: cancels gestures and drops stale selection.
    void refresh();
    const std::vector<int>& selectedMarkers() const { return selection; }
    // The markers as drawn now: the live preview during a gesture, else the model.
    std::vector<marker::Marker> shown() const;
    void select(std::vector<int> ids);
    bool editing() const { return editor.isVisible(); }
    juce::String targetLane() const;
    // Registry actions on the selection, or on the lane that has focus.
    void addAtPlayhead();
    void renameSelected();
    void toggleLockSelected();
    void loopSelected();
    void deleteSelection();
    void addLane();
    // The focused lane (else the first): colour through the shared picker, and order.
    void chooseLaneColour();
    void resetLaneColour();
    void moveLane(int delta);
    // The selected markers: a custom colour through the picker, or back to the lane's.
    void chooseMarkerColour();
    void resetMarkerColour();
    bool hasLanes() const { return !session.markerLanes().empty(); }
    static juce::Colour laneColour(int index);
    // A marker's own colour, else its lane's; the piano roll and the list paint with the same rule.
    static juce::Colour colourOf(const ProjectSession&, const marker::Marker&);
    static juce::Colour laneColourOf(const ProjectSession&, const juce::String& lane);
    // The host's colour picker: OK calls `apply` once.
    std::function<void(const juce::String& what, juce::Colour initial, std::function<void(juce::Colour)> apply)> onChooseColour;
    // onPreview: the gesture preview changed, so lines drawn elsewhere must follow it.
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
    friend struct MarkerChecks;
    enum class Gesture { none, create, move, resizeStart, resizeEnd, erase, resizeLane, pendingLane, moveLane };
    struct Row { marker::Lane lane; int index = 0, top = 0, height = 0; bool collapsed = false; };
    struct Editor : juce::TextEditor
    {
        explicit Editor(MarkerLanes&);
        void focusLost(FocusChangeType) override;
        bool keyPressed(const juce::KeyPress&) override;
        MarkerLanes& lanes;
    };
    std::vector<Row> rows() const;
    std::optional<Row> rowAt(float y) const;
    juce::Rectangle<float> boundsOf(const marker::Marker&, const Row&) const;
    std::optional<marker::Marker> markerAt(juce::Point<float>, const Row&) const;
    float xOf(double beat) const { return static_cast<float>(labelWidth + beat * scale - axisOffset); }
    double beatOf(float x) const { return std::max(0.0, (x - labelWidth + axisOffset) / scale); }
    double snap(double beat, bool bypass) const { return std::max(0.0, bypass ? beat : session.snapToGrid(beat, scale)); }
    bool inHeader(juce::Point<float> p) const { return p.x < viewX + labelWidth; }
    // The right-aligned "+" on a lane header's name line: adds a marker at the playhead on that lane.
    juce::Rectangle<int> addButtonOf(const Row& row) const { return { viewX + labelWidth - 24, row.top, 20, std::min(row.height, 20) }; }
    void commit(const juce::Result&);
    void cancelGesture();
    void showMarkerMenu(const marker::Marker&, juce::Point<int> screen);
    void showEmptyMenu(const Row&, double beat, juce::Point<int> screen);
    void showLaneMenu(const Row&, juce::Point<int> screen);
    void openEditor(int markerId, const juce::String& laneId);
    void finishEdit(bool commitValue);
    void renameNext(int direction);
    void setColour(juce::Colour);
    int laneDropIndex(float y) const;
    void convertSelected();
    void addMenuItem(juce::PopupMenu&, int id, const juce::String& text, bool enabled = true, bool ticked = false) const;

    ProjectSession& session;
    double scale;
    int labelWidth = 260, viewX = 0;
    double axisOffset = 0;
    double playheadBeat = 0;
    Tool tool = Tool::select;
    juce::MouseCursor toolCursor;
    std::vector<int> selection;
    juce::String focusedLane;
    Gesture gesture = Gesture::none;
    juce::Point<float> down, last;
    juce::String gestureLane;
    std::vector<marker::Marker> original;
    std::optional<std::vector<marker::Marker>> preview;
    std::vector<int> erased;
    int grabbed = 0, resizeOriginal = marker::defaultHeight;
    Editor editor { *this };
    int editedMarker = 0;
    juce::String editedLane;
};
}
