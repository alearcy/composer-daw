#pragma once
#include "ProjectSession.h"
#include "PresetLibrary.h"
#include "ComposerTheme.h"
#include <set>

namespace composer
{
// D59.5, D94: one preset library in the Browser (board 14): the Racks segment (read-only Templates on
// top, then My Racks) or the Tracks segment (My Tracks). Categories and their presets fold; the search
// filters this library's names. Double-click, Return or a drag inserts. Managing files (categories,
// rename, move, Trash) is not an undo step: it changes the library, not the project.
class PresetList final : public juce::Component, public juce::DragAndDropTarget
{
public:
    enum class Library { racks, tracks };
    PresetList(ProjectSession&, Library);
    ~PresetList() override;

    struct Row
    {
        enum class Kind { heading, templ, category, preset };
        Kind kind = Kind::heading;
        juce::String name, category; // a template's category is empty
        juce::File file;
        bool instrument = false;
        int count = 0;        // a category's presets
        juce::String caption; // a preset's kind: "FX", "Instrument", "Folder · 5"…
    };
    // A drag from the list carries this, read back by the drop targets.
    juce::var dragDescription(const Row&) const;
    // The rack preset a drag stands for (a template or a file), and its name; invalid for anything else.
    static juce::ValueTree presetFor(const juce::var& description, juce::String* name = nullptr);
    // Cheap checks while dragging, without reading the file.
    static bool isPresetDrag(const juce::var& description);      // a rack template or preset
    static bool isTrackPresetDrag(const juce::var& description); // a track preset
    static bool dragIsInstrument(const juce::var& description);

    Library library() const { return kind; }
    juce::File root() const;
    juce::String extension() const;
    // Rereads the library (files added in the Finder show on the next rescan).
    void rescan();
    void setSearch(const juce::String&);
    const std::vector<Row>& rows() const { return list; }
    int selectedRow() const { return selected; }
    void selectRow(int);
    void insertRow(int);
    // The row's context menu (Insert, Rename, Move to, Reveal in Finder, Move to Trash; New category).
    void showRowMenu(int);
    void renameRow(int);
    void newCategory();
    bool renaming() const { return editor != nullptr; }

    // The host inserts on the selected track (a rack) or below it (a track), and names it for the menus.
    std::function<void(const juce::ValueTree& preset, const juce::String& name)> onInsert;
    std::function<juce::String()> trackName;
    std::function<void(const juce::Result&)> onResult;

    void paint(juce::Graphics&) override;
    void paintOverChildren(juce::Graphics&) override;
    void resized() override;
    void mouseEnter(const juce::MouseEvent&) override;

    bool isInterestedInDragSource(const SourceDetails&) override;
    void itemDragMove(const SourceDetails&) override;
    void itemDragExit(const SourceDetails&) override;
    void itemDropped(const SourceDetails&) override;

    class List;
    static constexpr int rowHeight = 22, searchHeight = 24, footerHeight = 22;

private:
    friend class List;
    void rebuildRows();
    void result(const juce::Result&);
    void finishRename(bool commit);
    juce::Rectangle<int> rowBounds(int) const;
    int rowAt(juce::Point<int> inList) const;

    ProjectSession& session;
    Library kind;
    std::unique_ptr<List> body;
    juce::Viewport scroller;
    juce::TextEditor search;
    std::vector<Row> list;
    std::set<juce::String> foldedCategories;
    int selected = -1, hovered = -1, dropRow = -1;
    std::unique_ptr<juce::TextEditor> editor;
    int editing = -1;
    juce::ScopedMessageBox confirmation;
};

// D59.5, D94: "Save … as preset": a name and a category (an existing one, or New category… named next),
// then Overwrite / Keep both / Cancel when the name is taken there. The owner keeps one per surface.
class PresetSaver
{
public:
    struct Request
    {
        juce::File root;
        juce::String extension, title, message, name;
        std::function<juce::ValueTree()> make; // the preset, built when it is written
    };
    void open(juce::Component& host, Request);
    bool dialogOpen() const { return dialog != nullptr; }
    bool questionOpen() const { return asking; }
    std::function<void(const juce::Result&)> onResult; // failures only
    std::function<void()> onSaved;

private:
    void write(juce::Component& host, const Request&, const juce::String& category, const juce::String& name);
    juce::Component::SafePointer<juce::Component> dialog;
    juce::ScopedMessageBox question;
    bool asking = false;
};
}
