#pragma once
#include "ComposerTheme.h"
#include "ProjectSession.h"

namespace composer
{
// D53: the playlist, docked right of the arrangement like the channel strip on its left. Entries
// are reordered by dragging, removed with Delete, added from "+ Add block" or by dragging a block
// out of the arrangement lane. Every edit is one undo step through ProjectSession::setPlaylist.
class PlaylistPanel final : public juce::Component, public juce::DragAndDropTarget, private juce::Timer
{
public:
    static constexpr int rowHeight = 26, headerHeight = 64;
    // Drag description a lane block carries; the id follows the colon.
    static constexpr const char* dragPrefix = "arrangementBlock:";
    explicit PlaylistPanel(ProjectSession&);
    void refresh();
    std::function<void()> onChanged;
    std::function<void(juce::String)> onError;
    std::function<void(int)> onCommand;
    std::function<juce::String(int)> commandShortcut;

    void paint(juce::Graphics&) override;
    void resized() override;
    void mouseDown(const juce::MouseEvent&) override;
    void mouseDrag(const juce::MouseEvent&) override;
    void mouseUp(const juce::MouseEvent&) override;
    bool keyPressed(const juce::KeyPress&) override;
    bool isInterestedInDragSource(const SourceDetails&) override;
    void itemDragMove(const SourceDetails&) override;
    void itemDragExit(const SourceDetails&) override;
    void itemDropped(const SourceDetails&) override;

private:
    friend struct ArrangementStateChecks;
    void timerCallback() override;
    int rowAt(float y) const;
    int dropIndexAt(float y) const;
    juce::Rectangle<int> rowBounds(int index) const { return { 8, headerHeight + index * rowHeight, getWidth() - 16, rowHeight - 2 }; }
    juce::String lengthText(const arrangementTrack::Block&) const;
    void apply(const juce::Result&);
    void insert(int blockId, int index);
    // Moves entry `from` to the gap `to` (0..size), as a drop indicator shows it.
    void move(int from, int to);
    ProjectSession& session;
    juce::TextButton playButton { "Play" }, flattenButton { "Flatten..." }, addButton { "+ Add block" };
    style::ToolButton closeButton { style::Icon::close, "Close playlist" };
    int selected = -1, dragFrom = -1, dropIndex = -1, shownEntry = -2;
};
}
