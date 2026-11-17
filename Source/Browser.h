#pragma once
#include "PresetList.h"
#include "PluginList.h"
#include "AudioFileList.h"

namespace composer
{
// D94: the Browser, the right dock's third occupant beside the Playlist and Monitor FX (board 14). A bold
// "Browser" title and × over the Tracks | Racks | Plugins | Audio (D05) segments; the active segment's list fills the
// rest. Its left edge drags between 200 and 400 px; width and segment are per-user view state.
class Browser final : public juce::Component
{
public:
    enum Segment { tracks, racks, plugins, audio };
    explicit Browser(ProjectSession&);
    Segment segment() const { return shown; }
    void setSegment(Segment);
    int preferredWidth() const { return width; }
    PresetList& trackPresets() { return trackList; }
    PresetList& rackPresets() { return rackList; }
    PluginList& pluginList() { return plugins_; }
    AudioFileList& audioFiles() { return audio_; }
    void rescan();

    std::function<void(int)> onCommand;
    std::function<juce::String(int)> commandShortcut;
    std::function<void()> onLayoutChanged;
    void updateHints();

    void paint(juce::Graphics&) override;
    void resized() override;

    static constexpr int headerHeight = 32, segmentHeight = 24, minimumWidth = 200, maximumWidth = 400, edge = 6;

private:
    ProjectSession& session;
    PresetList trackList, rackList;
    PluginList plugins_;
    AudioFileList audio_;
    style::SegmentedControl segments { { "Tracks", "Racks", "Plugins", "Audio" } };
    style::ToolButton closeButton { style::Icon::close, "Close browser" };
    // The left edge drags the width; it sits over the lists, so they keep the panel's full width.
    struct Grip final : juce::Component
    {
        explicit Grip(Browser& b) : browser(b) { setMouseCursor(juce::MouseCursor::LeftRightResizeCursor); setTitle("Resize browser"); }
        void paint(juce::Graphics&) override;
        void mouseDown(const juce::MouseEvent&) override { start = browser.width; }
        void mouseDrag(const juce::MouseEvent&) override;
        void mouseUp(const juce::MouseEvent&) override;
        Browser& browser;
        int start = 248;
    } grip { *this };
    Segment shown = tracks;
    int width = 248;
};
}
