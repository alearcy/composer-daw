#include "MarkerList.h"
#include "MarkerLanes.h"

namespace composer
{
// A text cell: the row stays selectable by click, the value edits on a double-click.
struct MarkerList::Cell : juce::Label
{
    explicit Cell(MarkerList& o) : owner(o)
    {
        setEditable(false, true, false);
        setColour(textColourId, palette::text);
        setColour(textWhenEditingColourId, palette::text);
        setColour(backgroundWhenEditingColourId, palette::field);
        setColour(outlineWhenEditingColourId, palette::accent);
        setFont(juce::Font(juce::FontOptions(12.0f)));
    }
    void mouseDown(const juce::MouseEvent& e) override
    {
        owner.table.selectRowsBasedOnModifierKeys(row, e.mods, false);
        juce::Label::mouseDown(e);
    }
    void textWasEdited() override { owner.editCell(row, column, getText()); }
    MarkerList& owner;
    int row = 0, column = 0;
};

MarkerList::MarkerList(ProjectSession& s) : session(s)
{
    setTitle("Marker list");
    setDescription("Every marker of the project. Double-click an id, name, start or end to edit it; Enter commits, Escape "
                   "cancels. Click a lane, kind, anchor or colour to choose a value. Click the first column or press Return "
                   "to move the playhead there. Delete removes the selected markers.");
    table.setModel(this);
    table.setMultipleSelectionEnabled(true);
    table.setRowHeight(22);
    table.setColour(juce::ListBox::backgroundColourId, palette::canvas);
    auto& header = table.getHeader();
    const auto flags = juce::TableHeaderComponent::visible | juce::TableHeaderComponent::resizable;
    header.addColumn("", locate, 24, 24, 24, juce::TableHeaderComponent::visible);
    header.addColumn("ID", id, 44, 36, 80, flags);
    header.addColumn("Name", name, 180, 80, 600, flags);
    header.addColumn("Lane", lane, 110, 60, 300, flags);
    header.addColumn("Kind", kind, 60, 50, 100, flags);
    header.addColumn("Start", start, 110, 70, 200, flags);
    header.addColumn("End", end, 110, 70, 200, flags);
    header.addColumn("Anchor", anchor, 90, 70, 160, flags);
    header.addColumn("Colour", colour, 60, 40, 100, flags);
    addAndMakeVisible(table);
    refresh();
}

void MarkerList::refresh()
{
    const auto selected = [this]
    {
        std::vector<int> ids;
        for (int i = 0; i < table.getNumSelectedRows(); ++i)
            if (const auto row = table.getSelectedRow(i); row >= 0 && row < static_cast<int>(rows.size())) ids.push_back(rows[static_cast<size_t>(row)].id);
        return ids;
    }();
    rows = session.markers();
    lanes = session.markerLanes();
    table.updateContent();
    select(selected);
    table.repaint();
}

void MarkerList::select(const std::vector<int>& ids)
{
    const juce::ScopedValueSetter<bool> scope(selecting, true);
    juce::SparseSet<int> set;
    for (size_t i = 0; i < rows.size(); ++i)
        if (std::find(ids.begin(), ids.end(), rows[i].id) != ids.end()) set.addRange({ static_cast<int>(i), static_cast<int>(i) + 1 });
    table.setSelectedRows(set, juce::dontSendNotification);
}

juce::String MarkerList::cellText(int row, int column) const
{
    if (row < 0 || row >= static_cast<int>(rows.size())) return {};
    const auto& m = rows[static_cast<size_t>(row)];
    const auto format = session.transportFormat(0);
    switch (column)
    {
        case locate: return juce::String::fromUTF8("\xe2\x96\xb6");
        case id: return juce::String(m.id);
        case name: return m.name;
        case lane:
            for (const auto& l : lanes) if (l.id == m.lane) return l.name;
            return {};
        case kind: return m.range ? "Range" : "Point";
        case start: return session.formatPosition(format, m.start);
        case end: return m.range ? session.formatPosition(format, m.end) : juce::String();
        case anchor: return m.locked ? "Timecode" : "Musical";
        case colour: return m.colour.isTransparent() ? "Lane" : juce::String();
        default: return {};
    }
}

void MarkerList::paintRowBackground(juce::Graphics& g, int, int, int, bool selected)
{
    g.fillAll(selected ? palette::selection : palette::canvas);
}

void MarkerList::paintCell(juce::Graphics& g, int row, int column, int width, int height, bool)
{
    if (row < 0 || row >= static_cast<int>(rows.size())) return;
    const auto& m = rows[static_cast<size_t>(row)];
    if (column == colour)
    {
        g.setColour(MarkerLanes::colourOf(session, m));
        g.fillRect(juce::Rectangle<int>(4, 4, std::min(width - 8, 28), height - 8));
        return;
    }
    if (column == id || column == name || column == start || column == end) return; // labels paint these
    g.setColour(column == locate ? palette::accent : palette::text);
    g.setFont(12.0f);
    g.drawText(cellText(row, column), 4, 0, width - 8, height, column == locate ? juce::Justification::centred
                                                                                 : juce::Justification::centredLeft, true);
}

juce::Component* MarkerList::refreshComponentForCell(int row, int column, bool, juce::Component* existing)
{
    const bool editable = (column == id || column == name || column == start || (column == end && row >= 0
                          && row < static_cast<int>(rows.size()) && rows[static_cast<size_t>(row)].range));
    if (!editable) { delete existing; return nullptr; }
    auto* cell = dynamic_cast<Cell*>(existing);
    if (!cell) { delete existing; cell = new Cell(*this); }
    cell->row = row;
    cell->column = column;
    cell->setText(cellText(row, column), juce::dontSendNotification);
    cell->setTitle(table.getHeader().getColumnName(column));
    return cell;
}

juce::PopupMenu MarkerList::cellMenu(int row, int column) const
{
    juce::PopupMenu menu;
    if (row < 0 || row >= static_cast<int>(rows.size())) return menu;
    const auto& m = rows[static_cast<size_t>(row)];
    switch (column)
    {
        case lane:
            for (size_t i = 0; i < lanes.size(); ++i) menu.addItem(static_cast<int>(i) + 1, lanes[i].name, true, lanes[i].id == m.lane);
            break;
        case kind: menu.addItem(1, "Point", true, !m.range); menu.addItem(2, "Range", true, m.range); break;
        case anchor: menu.addItem(1, "Musical", true, !m.locked); menu.addItem(2, "Locked to Timecode", true, m.locked); break;
        case colour:
            menu.addItem(1, "Use Marker Track Colour", true, m.colour.isTransparent());
            menu.addItem(2, "Marker Colour...", true, !m.colour.isTransparent());
            break;
        default: break;
    }
    return menu;
}

void MarkerList::chooseCell(int row, int column, int choice)
{
    if (choice <= 0 || row < 0 || row >= static_cast<int>(rows.size())) return;
    auto m = rows[static_cast<size_t>(row)];
    switch (column)
    {
        case lane:
            if (choice > static_cast<int>(lanes.size())) return;
            m.lane = lanes[static_cast<size_t>(choice - 1)].id;
            break;
        case kind:
            // A new range spans one bar of the meter where it starts.
            if ((choice == 2) == m.range) return;
            m.range = choice == 2;
            m.end = m.range ? m.start + meter::barLength(session.timeSignatureAt(m.start)) : m.start;
            break;
        case anchor: m.locked = choice == 2; break;
        case colour:
            if (choice == 2)
            {
                // The picker answers later; the marker is found again by id then.
                if (!onChooseColour) return;
                juce::Component::SafePointer<MarkerList> safe(this);
                const auto markerId = m.id;
                onChooseColour("Marker", MarkerLanes::colourOf(session, m), [safe, markerId](juce::Colour chosen)
                {
                    if (safe == nullptr) return;
                    if (auto found = safe->session.markerById(markerId))
                    { found->colour = chosen; safe->commit(safe->session.updateMarker(markerId, *found, "Marker colour")); }
                });
                return;
            }
            m.colour = {};
            break;
        default: return;
    }
    commit(session.updateMarker(m.id, m, "Change marker"));
}

void MarkerList::editCell(int row, int column, const juce::String& text)
{
    if (row < 0 || row >= static_cast<int>(rows.size())) return;
    auto m = rows[static_cast<size_t>(row)];
    const auto original = m.id;
    if (column == id)
    {
        if (!text.trim().containsOnly("0123456789") || text.trim().isEmpty())
        { if (onError) onError("A marker id must be a positive number."); refresh(); return; }
        m.id = text.trim().getIntValue();
    }
    else if (column == name) m.name = text;
    else if (column == start || column == end)
    {
        const auto beat = session.parsePosition(session.transportFormat(0), text.trim());
        if (!beat) { if (onError) onError("Type a position in the transport format."); refresh(); return; }
        // Moving the start keeps a range's length; the end only resizes it.
        if (column == start) { m.end += *beat - m.start; m.start = *beat; if (!m.range) m.end = m.start; }
        else m.end = *beat;
    }
    else return;
    commit(session.updateMarker(original, m, "Edit marker"));
}

void MarkerList::cellClicked(int row, int column, const juce::MouseEvent& e)
{
    if (row < 0 || row >= static_cast<int>(rows.size())) return;
    if (column == locate) { if (onLocate) onLocate(rows[static_cast<size_t>(row)].start); return; }
    auto menu = cellMenu(row, column);
    if (menu.getNumItems() == 0) return;
    juce::Component::SafePointer<MarkerList> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ e.getScreenX(), e.getScreenY(), 1, 1 }),
        [safe, row, column](int choice) { if (safe) safe->chooseCell(row, column, choice); });
}

void MarkerList::selectedRowsChanged(int)
{
    if (selecting || !onSelect) return;
    std::vector<int> ids;
    for (int i = 0; i < table.getNumSelectedRows(); ++i)
        if (const auto row = table.getSelectedRow(i); row >= 0 && row < static_cast<int>(rows.size())) ids.push_back(rows[static_cast<size_t>(row)].id);
    onSelect(ids);
}

void MarkerList::deleteKeyPressed(int)
{
    std::vector<int> ids;
    for (int i = 0; i < table.getNumSelectedRows(); ++i)
        if (const auto row = table.getSelectedRow(i); row >= 0 && row < static_cast<int>(rows.size())) ids.push_back(rows[static_cast<size_t>(row)].id);
    commit(session.removeMarkers(ids));
}

void MarkerList::returnKeyPressed(int row)
{
    if (row >= 0 && row < static_cast<int>(rows.size()) && onLocate) onLocate(rows[static_cast<size_t>(row)].start);
}

bool MarkerList::keyPressed(const juce::KeyPress& key)
{
    if (key != juce::KeyPress(juce::KeyPress::spaceKey) || !onPlayFrom) return false;
    const auto row = table.getSelectedRow();
    onPlayFrom(row >= 0 && row < static_cast<int>(rows.size()) ? std::optional<double>(rows[static_cast<size_t>(row)].start) : std::nullopt);
    return true;
}

void MarkerList::commit(const juce::Result& result)
{
    if (result.failed() && onError) onError(result.getErrorMessage());
    if (onChanged) onChanged();
    refresh();
}
}
