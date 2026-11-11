#pragma once
#include "ComposerTheme.h"
#include "ProjectSession.h"

namespace composer
{
// D45: every marker in one table. Id, name, start and end edit inline on a double-click; lane,
// kind, anchor and colour open a menu on a click; the first column locates. Positions use the
// transport's primary format. The selection is the arrangement's marker selection.
class MarkerList final : public juce::Component, private juce::TableListBoxModel
{
public:
    enum Column { locate = 1, id, name, lane, kind, start, end, anchor, colour };
    explicit MarkerList(ProjectSession&);
    void refresh();
    void select(const std::vector<int>& ids);
    // Commits a typed value for one cell; the table's labels and the checks share this path.
    void editCell(int row, int column, const juce::String& text);
    void chooseCell(int row, int column, int choice);
    juce::PopupMenu cellMenu(int row, int column) const;
    juce::String cellText(int row, int column) const;
    std::function<void()> onChanged;
    std::function<void(juce::String)> onError;
    std::function<void(std::vector<int>)> onSelect;
    std::function<void(double)> onLocate;
    // Space: play from the selected marker, or stop when already playing.
    std::function<void(std::optional<double>)> onPlayFrom;
    std::function<void(const juce::String& what, juce::Colour initial, std::function<void(juce::Colour)> apply)> onChooseColour;
    juce::TableListBox table;
    const std::vector<marker::Marker>& shown() const { return rows; }
    void resized() override { table.setBounds(getLocalBounds()); }
    bool keyPressed(const juce::KeyPress&) override;

private:
    struct Cell;
    int getNumRows() override { return static_cast<int>(rows.size()); }
    void paintRowBackground(juce::Graphics&, int row, int width, int height, bool selected) override;
    void paintCell(juce::Graphics&, int row, int column, int width, int height, bool selected) override;
    juce::Component* refreshComponentForCell(int row, int column, bool selected, juce::Component* existing) override;
    void cellClicked(int row, int column, const juce::MouseEvent&) override;
    void selectedRowsChanged(int) override;
    void deleteKeyPressed(int) override;
    void returnKeyPressed(int) override;
    void commit(const juce::Result&);
    ProjectSession& session;
    std::vector<marker::Marker> rows;
    std::vector<marker::Lane> lanes;
    bool selecting = false;
};
}
