#include "PlaylistPanel.h"
#include "Commands.h"

namespace composer
{
using arrangementTrack::Block;

PlaylistPanel::PlaylistPanel(ProjectSession& s) : session(s)
{
    setTitle("Playlist");
    setDescription("Arrangement blocks in play order. Drag an entry to reorder it, Delete removes the selected entry, "
                   "\"+ Add block\" or dragging a block from the arrangement lane appends one.");
    setWantsKeyboardFocus(true);
    for (auto* button : { &playButton, &flattenButton, &addButton }) addAndMakeVisible(button);
    addAndMakeVisible(closeButton);
    closeButton.onClick = [this] { if (onCommand) onCommand(command::togglePlaylistPanel); };
    playButton.onClick = [this] { if (onCommand) onCommand(command::togglePlaylistPlayback); };
    flattenButton.onClick = [this] { if (onCommand) onCommand(command::flattenPlaylist); };
    addButton.onClick = [this]
    {
        juce::PopupMenu menu;
        menu.setLookAndFeel(&getLookAndFeel());
        for (const auto& b : session.arrangementBlocks()) menu.addItem(b.id, b.name);
        juce::Component::SafePointer<PlaylistPanel> safe(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(addButton), [safe](int id)
        { if (safe && id > 0) safe->insert(id, static_cast<int>(safe->session.playlist().size())); });
    };
    startTimerHz(10);
}
void PlaylistPanel::refresh()
{
    const auto entries = session.playlist();
    if (selected >= static_cast<int>(entries.size())) selected = static_cast<int>(entries.size()) - 1;
    playButton.setButtonText(session.playlistPlayback() ? "Stop" : "Play");
    const auto hint = [this](juce::Button& b, int id)
    { b.setTooltip(b.getButtonText() + (commandShortcut ? " (" + commandShortcut(id) + ")" : juce::String())); };
    hint(playButton, command::togglePlaylistPlayback);
    hint(flattenButton, command::flattenPlaylist);
    closeButton.setTooltip("Close playlist" + (commandShortcut ? " (" + commandShortcut(command::togglePlaylistPanel) + ")" : juce::String()));
    playButton.setEnabled(!entries.empty() || session.playlistPlayback());
    flattenButton.setEnabled(!entries.empty());
    addButton.setEnabled(!session.arrangementBlocks().empty());
    resized();
    repaint();
}
void PlaylistPanel::timerCallback()
{
    // The playing entry and the Play/Stop state follow the transport.
    const auto entry = session.playlistCurrentEntry();
    if (entry != shownEntry) { shownEntry = entry; refresh(); }
}
void PlaylistPanel::resized()
{
    closeButton.setBounds(getWidth() - 30, 3, 24, 24);
    playButton.setBounds(8, 30, 64, 24);
    flattenButton.setBounds(76, 30, getWidth() - 84, 24);
    addButton.setBounds(8, headerHeight + static_cast<int>(session.playlist().size()) * rowHeight + 4, getWidth() - 16, 24);
}
juce::String PlaylistPanel::lengthText(const Block& b) const
{
    const auto bars = session.barsInRange(b.start - 1.0e-6, b.end + 1.0e-6);
    const auto onBar = [&](double beat)
    { return std::any_of(bars.begin(), bars.end(), [beat](const auto& bar) { return std::abs(bar.start - beat) < 1.0e-6; }); };
    if (onBar(b.start) && onBar(b.end))
    {
        const auto count = std::count_if(bars.begin(), bars.end(), [&](const auto& bar)
            { return bar.start > b.start - 1.0e-6 && bar.start < b.end - 1.0e-6; });
        return juce::String(count) + (count == 1 ? " bar" : " bars");
    }
    return juce::String(b.length(), 2) + " beats";
}
void PlaylistPanel::paint(juce::Graphics& g)
{
    g.fillAll(palette::surface);
    g.setColour(palette::secondary);
    g.setFont(style::font(static_cast<float>(style::metrics::small)).withExtraKerningFactor(0.06f));
    g.drawText("PLAYLIST", 10, 6, getWidth() - 20, 18, juce::Justification::centredLeft);
    const auto entries = session.playlist();
    const auto blocks = session.arrangementBlocks();
    double total = 0;
    for (int i = 0; i < static_cast<int>(entries.size()); ++i)
    {
        const auto found = std::find_if(blocks.begin(), blocks.end(), [&](const auto& b) { return b.id == entries[static_cast<size_t>(i)]; });
        if (found == blocks.end()) continue;
        total += found->length();
        const auto r = rowBounds(i);
        const bool playing = i == session.playlistCurrentEntry();
        g.setColour(i == selected ? palette::field : palette::surface.brighter(0.04f));
        g.fillRoundedRectangle(r.toFloat(), 3);
        if (playing)
        {
            g.setColour(palette::accent);
            g.drawRoundedRectangle(r.toFloat().reduced(0.5f), 3, 1.5f);
        }
        const auto colour = found->colour.getAlpha() > 0 ? found->colour
            : style::colours::tracks[static_cast<size_t>(found->id) % style::colours::tracks.size()];
        g.setColour(palette::secondary);
        g.setFont(11.0f);
        g.drawText(juce::String(i + 1), r.withWidth(20), juce::Justification::centred);
        g.setColour(colour);
        g.fillRect(r.getX() + 22, r.getY() + 4, 4, r.getHeight() - 8);
        g.setColour(palette::text);
        g.setFont(13.0f);
        g.drawText(found->name, r.withTrimmedLeft(32).withTrimmedRight(58), juce::Justification::centredLeft, true);
        g.setColour(palette::secondary);
        g.setFont(11.0f);
        g.drawText(lengthText(*found), r.withTrimmedRight(6), juce::Justification::centredRight);
    }
    if (dropIndex >= 0)
    {
        g.setColour(palette::accent);
        g.fillRect(8, headerHeight + dropIndex * rowHeight - 2, getWidth() - 16, 2);
    }
    const int footer = addButton.getBottom() + 8;
    g.setColour(palette::secondary);
    g.setFont(11.0f);
    if (entries.empty())
        g.drawFittedText("Add blocks with \"+ Add block\" or drag them here from the arrangement lane.",
                         10, footer, getWidth() - 20, 40, juce::Justification::topLeft, 3);
    else
        g.drawText("Total " + juce::String(total, 1) + " beats", 10, footer, getWidth() - 20, 16, juce::Justification::centredLeft);
}
int PlaylistPanel::rowAt(float y) const
{
    const auto index = static_cast<int>(std::floor((y - headerHeight) / rowHeight));
    return y >= headerHeight && index < static_cast<int>(session.playlist().size()) ? index : -1;
}
int PlaylistPanel::dropIndexAt(float y) const
{
    return std::clamp(static_cast<int>(std::lround((y - headerHeight) / rowHeight)), 0, static_cast<int>(session.playlist().size()));
}
void PlaylistPanel::apply(const juce::Result& result)
{
    if (result.failed() && onError) onError(result.getErrorMessage());
    refresh();
    if (result.wasOk() && onChanged) onChanged();
}
void PlaylistPanel::insert(int blockId, int index)
{
    auto entries = session.playlist();
    index = std::clamp(index, 0, static_cast<int>(entries.size()));
    entries.insert(entries.begin() + index, blockId);
    selected = index;
    apply(session.setPlaylist(entries));
}
void PlaylistPanel::mouseDown(const juce::MouseEvent& e)
{
    grabKeyboardFocus();
    selected = dragFrom = rowAt(e.position.y);
    repaint();
}
void PlaylistPanel::mouseDrag(const juce::MouseEvent& e)
{
    if (dragFrom < 0 || e.getDistanceFromDragStart() < 4) return;
    dropIndex = dropIndexAt(e.position.y);
    repaint();
}
void PlaylistPanel::mouseUp(const juce::MouseEvent&)
{
    const auto from = dragFrom, to = dropIndex;
    dragFrom = dropIndex = -1;
    repaint();
    move(from, to);
}
void PlaylistPanel::move(int from, int to)
{
    auto entries = session.playlist();
    if (!juce::isPositiveAndBelow(from, static_cast<int>(entries.size())) || to < 0 || to == from || to == from + 1) return;
    const auto moved = entries[static_cast<size_t>(from)];
    entries.erase(entries.begin() + from);
    const auto target = to > from ? to - 1 : to;
    entries.insert(entries.begin() + target, moved);
    selected = target;
    apply(session.setPlaylist(entries));
}
bool PlaylistPanel::keyPressed(const juce::KeyPress& key)
{
    auto entries = session.playlist();
    if ((key == juce::KeyPress::deleteKey || key == juce::KeyPress::backspaceKey)
        && juce::isPositiveAndBelow(selected, static_cast<int>(entries.size())))
    {
        entries.erase(entries.begin() + selected);
        apply(session.setPlaylist(entries));
        return true;
    }
    if (key == juce::KeyPress::upKey || key == juce::KeyPress::downKey)
    {
        selected = std::clamp(selected + (key == juce::KeyPress::upKey ? -1 : 1), 0, std::max(0, static_cast<int>(entries.size()) - 1));
        repaint();
        return true;
    }
    return false;
}
bool PlaylistPanel::isInterestedInDragSource(const SourceDetails& details)
{
    return details.description.toString().startsWith(dragPrefix);
}
void PlaylistPanel::itemDragMove(const SourceDetails& details)
{
    dropIndex = dropIndexAt(static_cast<float>(details.localPosition.y));
    repaint();
}
void PlaylistPanel::itemDragExit(const SourceDetails&) { dropIndex = -1; repaint(); }
void PlaylistPanel::itemDropped(const SourceDetails& details)
{
    const auto index = dropIndexAt(static_cast<float>(details.localPosition.y));
    dropIndex = -1;
    insert(details.description.toString().fromFirstOccurrenceOf(":", false, false).getIntValue(), index);
}
}
