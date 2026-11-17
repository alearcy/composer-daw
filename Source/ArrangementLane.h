#pragma once
#include "ComposerTheme.h"
#include "ProjectSession.h"

namespace composer
{
// D53: the arrangement track under the marker lanes, in the timeline's sticky header. Blocks are
// drawn by dragging empty lane space, moved by dragging (Alt copies), resized by their edges; each
// gesture writes once on mouse up, so it is one undo step.
class ArrangementLane final : public juce::Component
{
public:
    static constexpr int height = 24;
    ArrangementLane(ProjectSession&, double pixelsPerBeat);
    int totalHeight() const { return session.arrangementTrackShown() ? height : 0; }
    // D105: axisOffset is the arrangement axis window's left edge in whole-arrangement pixels.
    void setView(int labelWidth, int viewX, double axisOffset = 0);
    void setScale(double pixelsPerBeat);
    void setPlayhead(double beat);
    void refresh();
    int selectedBlock() const { return selected; }
    void select(int id);
    // Registry actions on the selected block. Rename edits the name inline over the block; Enter
    // commits, Escape cancels, Tab/Shift-Tab commit and move to the next/previous block.
    void renameSelected();
    // The arranged tool's pointer over empty lane space, like over the track rows.
    void setToolCursor(juce::MouseCursor cursor) { toolCursor = std::move(cursor); }
    // The LIST chip is lit while the playlist panel is open.
    void setPlaylistShown(bool shown) { if (playlistShown != shown) { playlistShown = shown; repaint(); } }
    bool editing() const { return editor.isVisible(); }
    void showBlockMenu(int id, juce::Point<int> screen);
    std::function<void()> onChanged, onLayout;
    // Scrolls the timeline so a beat range is visible (inline rename moving with Tab).
    std::function<void(double start, double end)> onReveal;
    // The host's colour picker: OK calls `apply` once.
    std::function<void(const juce::String& what, juce::Colour initial, std::function<void(juce::Colour)> apply)> onChooseColour;
    std::function<void(juce::String)> onError;
    std::function<void(int)> onCommand;
    std::function<juce::String(int)> commandShortcut;
    std::function<bool(const juce::KeyPress&)> onCommandKey;

    void paint(juce::Graphics&) override;
    void mouseMove(const juce::MouseEvent&) override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    void mouseDoubleClick(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;

private:
    friend struct ArrangementStateChecks;
    enum class Gesture { none, create, move, resizeStart, resizeEnd };
    float xOf(double beat) const { return static_cast<float>(labelWidth + beat * scale - axisOffset); }
    double beatOf(float x) const { return (x - labelWidth + axisOffset) / scale; }
    double snap(double beat, bool bypass) const { return std::max(0.0, bypass ? beat : session.snapToGrid(beat, scale)); }
    std::optional<arrangementTrack::Block> blockAt(float x) const;
    Gesture edgeAt(const arrangementTrack::Block&, float x) const;
    juce::Rectangle<float> boundsOf(const arrangementTrack::Block&) const;
    juce::Rectangle<int> addButton() const { return { viewX + labelWidth - 24, 3, 20, height - 6 }; }
    // A raised body is 2 px shorter than its bounds (the shadow strip below), so the chips start at 4:
    // their bodies are centred on the lane like the caption and the "+".
    juce::Rectangle<int> playlistButton() const { return { viewX + labelWidth - 60, 4, 34, height - 6 }; }
    juce::Rectangle<int> weldButton() const { return { viewX + labelWidth - 86, 4, 24, height - 6 }; }
    struct Editor : juce::TextEditor
    {
        explicit Editor(ArrangementLane& l) : lane(l) {}
        bool keyPressed(const juce::KeyPress&) override;
        void focusLost(FocusChangeType) override { if (isVisible()) lane.finishRename(true, 0); }
        ArrangementLane& lane;
    };
    void beginRename(int id);
    void finishRename(bool commit, int step);
    void positionEditor();
    Editor editor { *this };
    int renaming = 0;
    juce::MouseCursor toolCursor;
    bool playlistShown = false;
    void apply(const juce::Result&);
    ProjectSession& session;
    double scale = 18, playheadBeat = 0;
    int labelWidth = 130, viewX = 0, selected = 0;
    double axisOffset = 0;
    Gesture gesture = Gesture::none;
    arrangementTrack::Block ghost, original;
    bool copying = false;
    juce::Point<float> down;
};
// Four bars of the meter map from `beat`: the length of a block inserted from a command.
double arrangementBlockLength(const ProjectSession&, double beat);
}
