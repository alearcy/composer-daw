#pragma once
#include "ProjectSession.h"
#include "ComposerTheme.h"
#include <optional>
#include <set>

namespace composer
{
// D94: the Browser's Plugins segment (board 14). Favourites, then Instruments and Effects by maker,
// makers foldable; the search matches name and maker. A star toggles a favourite (per-user state).
// Double-click, Return or a drag inserts; Rescan runs the plugin scan (Discover plugins).
class PluginList final : public juce::Component
{
public:
    explicit PluginList(ProjectSession&);
    ~PluginList() override;

    struct Row
    {
        enum class Kind { heading, maker, plugin };
        Kind kind = Kind::heading;
        juce::String name, group; // a maker's and a plugin's group: "favourites", "instruments", "effects"
        juce::PluginDescription plugin;
        bool favourite = false;
        int count = 0; // a maker's plugins
    };
    // A drag carries the whole description, so a drop target needs nothing else to load it.
    static juce::var dragDescription(const juce::PluginDescription&);
    static std::optional<juce::PluginDescription> pluginFor(const juce::var& description);
    static juce::String formatName(const juce::PluginDescription&);

    // Rereads the installed plugins and the favourites.
    void rescan();
    void setSearch(const juce::String&);
    const std::vector<Row>& rows() const { return list; }
    int selectedRow() const { return selected; }
    void selectRow(int);
    void insertRow(int);
    void toggleFavourite(int);

    std::function<void(const juce::PluginDescription&)> onInsert;
    std::function<void()> onRescan;

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    void mouseEnter(const juce::MouseEvent&) override;
    void visibilityChanged() override;

    class List;
    static constexpr int rowHeight = 22, searchHeight = 24, footerHeight = 22;

private:
    friend class List;
    void rebuildRows();
    juce::Rectangle<int> rowBounds(int) const;
    int rowAt(juce::Point<int> inList) const;

    ProjectSession& session;
    std::unique_ptr<List> body;
    juce::Viewport scroller;
    juce::TextEditor search;
    juce::TextButton rescanButton { "Rescan" };
    std::vector<Row> list;
    std::set<juce::String> foldedMakers; // "group/maker"
    int selected = -1, hovered = -1, installed = 0;
};
}
