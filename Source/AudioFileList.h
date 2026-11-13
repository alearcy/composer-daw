#pragma once
#include "ProjectSession.h"
#include "ComposerTheme.h"
#include <map>
#include <set>

namespace composer
{
// D05: the Browser's Audio segment (board 3 of the Audio Editing canvas). The folders the composer added
// (per-user settings, never project data), each with its listed audio files and subfolders; folders fold
// with ▾/▸ and show how many files they hold. Rows follow PluginList's pattern: 22 px, field hover, the
// accent selection edge, the length and format as the caption, rate and channels in the tooltip. The search
// filters file names across every folder and opens the folders that hold a match. A row or a Cmd
// multi-selection drags onto the arrangement; Return imports the selection onto the selected track at the
// playhead. A top-level folder's menu runs Show in Finder, Rescan Folder and Remove Folder from Browser.
class AudioFileList final : public juce::Component
{
public:
    explicit AudioFileList(ProjectSession&);
    ~AudioFileList() override;

    struct Row
    {
        enum class Kind { heading, folder, file };
        Kind kind = Kind::heading;
        juce::File file; // the folder, or the audio file
        juce::File root; // the top-level folder it belongs to
        int depth = 0, count = 0;
        bool open = false;
    };
    static juce::var dragDescription(const juce::Array<juce::File>&);
    static juce::Array<juce::File> filesFor(const juce::var& description);

    // Rereads every folder's files.
    void rescan();
    const std::vector<Row>& rows() const { return list; }
    void setSearch(const juce::String&);
    juce::String searchText() const { return search.getText(); }
    void selectRow(int index, juce::ModifierKeys mods = {});
    int selectedRow() const { return selected; }
    juce::Array<juce::File> selectedFiles() const;
    // The top-level folder the folder commands act on: the selected row's, or the one whose menu opened.
    juce::File targetFolder() const { return target; }
    void toggleFolder(int index);
    // Return: imports the selected files; false when no file is selected.
    bool activateSelected();
    juce::String captionFor(const juce::File&) const;
    juce::String tooltipFor(const juce::File&) const;
    juce::PopupMenu folderMenu() const;
    void showFolderMenu(int index);

    std::function<void(const juce::Array<juce::File>&)> onImport;
    std::function<void(int)> onCommand;
    std::function<juce::String(int)> commandShortcut;

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    void visibilityChanged() override;

    class List;
    static constexpr int rowHeight = 22, searchHeight = 24, footerHeight = 22;

private:
    friend class List;
    void rebuildRows();
    juce::Rectangle<int> rowBounds(int) const;
    int rowAt(juce::Point<int>) const;
    struct Info { juce::String caption, tooltip; };
    const Info& infoFor(const juce::File&) const;

    ProjectSession& session;
    std::unique_ptr<List> body;
    juce::Viewport scroller;
    juce::TextEditor search;
    juce::TextButton addButton { juce::String::fromUTF8("Add folder…") };
    std::vector<Row> list;
    std::map<juce::String, std::vector<juce::File>> scanned; // top folder path → its listed files
    std::set<juce::String> opened;                           // folder paths shown open
    std::set<juce::String> picked;                           // selected file paths
    mutable std::map<juce::String, Info> infos;
    mutable juce::AudioFormatManager formats;
    juce::File target;
    int selected = -1, hovered = -1;
};
}
