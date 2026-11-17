#pragma once
#include "ComposerTheme.h"
#include "ProjectSession.h"
#include <ComposerStyle.h>
#include <functional>
#include <vector>

namespace composer
{
namespace quarantineView
{
inline juce::String day(juce::Time time)
{
    return juce::String(time.getDayOfMonth()) + " " + time.getMonthName(true) + " " + juce::String(time.getYear());
}
}

// D88: shown once over the workspace when a project opens with quarantined plugins: one row per slot
// (plugin, place, reason). Return, Escape or a click outside continues; both buttons run a command.
class QuarantineNotice final : public juce::Component
{
public:
    // The kit's NoticeBox (shared with D05's missing-audio notice) with the quarantine's words.
    QuarantineNotice(std::vector<ProjectSession::QuarantinedSlot> found, std::function<void()> showList, std::function<void()> close)
        : slots(std::move(found)), box(content(slots), std::move(showList), {}, std::move(close))
    {
        setTitle("Quarantined plugins");
        setWantsKeyboardFocus(true);
        addAndMakeVisible(box);
    }
    static style::NoticeContent content(const std::vector<ProjectSession::QuarantinedSlot>& slots)
    {
        style::NoticeContent c;
        juce::StringArray names;
        for (const auto& slot : slots) names.addIfNotAlreadyThere(slot.plugin);
        c.title = "Quarantined plugins";
        c.heading = juce::String(names.size()) + (names.size() == 1 ? " plugin is quarantined" : " plugins are quarantined");
        c.body = "They were not loaded. Their settings, automation and routing are kept and saved with the project. "
                 "Effects pass audio through; instruments are silent.";
        c.captions = { "Plugin", "Place", "Reason" };
        for (const auto& slot : slots) c.rows.push_back({ slot.plugin, slot.place, slot.reason });
        c.secondary = juce::String::fromUTF8("Show quarantined plugins…");
        c.primary = juce::String::fromUTF8("Continue ↩");
        return c;
    }
    void resized() override { box.setBounds(getLocalBounds()); }
    bool keyPressed(const juce::KeyPress& key) override { return box.keyPressed(key); }
    void focusGained(FocusChangeType) override { box.grabKeyboardFocus(); }
    const std::vector<ProjectSession::QuarantinedSlot>& listed() const { return slots; }

private:
    std::vector<ProjectSession::QuarantinedSlot> slots;
    style::NoticeBox box;
};

// D88: Settings › Plugins: the plugins this computer refuses to load. Selecting a row makes it the
// target of the Retry and Release commands, which the two buttons run.
class QuarantineList final : public juce::Component, private juce::ListBoxModel
{
public:
    struct Actions
    {
        std::function<std::vector<ProjectSession::QuarantinedPlugin>()> read;
        std::function<void(const juce::String& pluginIdentifier)> select;
        std::function<void()> retry, release;
        std::function<juce::String(bool retry)> shortcut;
    };
    explicit QuarantineList(Actions handlers) : actions(std::move(handlers))
    {
        setTitle("Quarantined plugins");
        rows.setModel(this);
        rows.setRowHeight(26);
        rows.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        rows.setTitle("Quarantined plugins");
        addAndMakeVisible(rows);
        retry.setButtonText("Retry");
        release.setButtonText("Release");
        retry.onClick = [this] { if (actions.retry) actions.retry(); refresh(); };
        release.onClick = [this] { if (actions.release) actions.release(); refresh(); };
        for (auto* button : { &retry, &release }) addAndMakeVisible(*button);
        refresh();
    }
    void refresh()
    {
        const auto selected = selectedId();
        entries = actions.read ? actions.read() : std::vector<ProjectSession::QuarantinedPlugin>();
        rows.updateContent();
        rows.deselectAllRows();
        for (size_t i = 0; i < entries.size(); ++i)
            if (entries[i].id == selected) rows.selectRow(static_cast<int>(i));
        selectionChanged();
        resized();
        repaint();
        if (auto* parent = getParentComponent()) parent->resized();
    }
    juce::String selectedId() const
    {
        const int row = rows.getSelectedRow();
        return juce::isPositiveAndBelow(row, static_cast<int>(entries.size())) ? entries[static_cast<size_t>(row)].id : juce::String();
    }
    int preferredHeight() const
    {
        if (entries.empty()) return 24 + 26;
        return 24 + 18 + std::min(static_cast<int>(entries.size()), 5) * 26 + 8 + 24 + 4 + 34;
    }
    void resized() override
    {
        auto area = getLocalBounds();
        area.removeFromTop(24);
        const bool any = !entries.empty();
        rows.setVisible(any); retry.setVisible(any); release.setVisible(any);
        if (!any) return;
        area.removeFromTop(18);
        rows.setBounds(area.removeFromTop(std::min(static_cast<int>(entries.size()), 5) * 26));
        area.removeFromTop(8);
        auto buttons = area.removeFromTop(24);
        retry.setBounds(buttons.removeFromLeft(64));
        buttons.removeFromLeft(8);
        release.setBounds(buttons.removeFromLeft(72));
    }
    void paint(juce::Graphics& g) override
    {
        auto area = getLocalBounds();
        auto top = area.removeFromTop(24);
        g.setColour(palette::secondary);
        g.setFont(style::font());
        g.drawText("Quarantined plugins", top.removeFromLeft(160), juce::Justification::centredLeft, true);
        top.removeFromLeft(8);
        g.setFont(style::font(style::metrics::small));
        g.drawText("Not loaded in any project on this computer until released.", top, juce::Justification::centredLeft, true);
        if (entries.empty())
        {
            g.setColour(palette::disabled);
            g.setFont(style::font());
            g.drawText("No plugin is quarantined.", area.removeFromTop(26).reduced(8, 0), juce::Justification::centredLeft, true);
            return;
        }
        const auto heads = columns(area.removeFromTop(18));
        const char* const captions[] { "PLUGIN", "FORMAT", "REASON", "SINCE" };
        for (size_t i = 0; i < 4; ++i) g.drawText(captions[i], heads[i], juce::Justification::centredLeft, true);
        area.removeFromTop(rows.getHeight() + 8 + 24 + 4);
        g.drawFittedText("Retry loads the selected plugin once under the load guard and releases it only if it loads. "
                         "Release trusts it again without a test. Both keep the slots' settings.",
                         area.removeFromTop(34), juce::Justification::topLeft, 2, 1.0f);
    }

private:
    static std::array<juce::Rectangle<int>, 4> columns(juce::Rectangle<int> row)
    {
        row = row.reduced(8, 0);
        std::array<juce::Rectangle<int>, 4> cells;
        cells[3] = row.removeFromRight(90); row.removeFromRight(12);
        cells[0] = row.removeFromLeft(170); row.removeFromLeft(12);
        cells[1] = row.removeFromLeft(70); row.removeFromLeft(12);
        cells[2] = row;
        return cells;
    }
    int getNumRows() override { return static_cast<int>(entries.size()); }
    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (!juce::isPositiveAndBelow(row, static_cast<int>(entries.size()))) return;
        const juce::Rectangle<int> bounds(0, 0, width, height);
        if (selected) { g.setColour(palette::field); g.fillRect(bounds); style::paintSelectionEdge(g, bounds); }
        const auto& entry = entries[static_cast<size_t>(row)];
        const auto cells = columns(bounds);
        g.setFont(style::font());
        g.setColour(palette::text);      g.drawText(entry.name, cells[0], juce::Justification::centredLeft, true);
        g.setColour(palette::secondary);
        g.drawText(entry.format == "AudioUnit" ? juce::String("AU") : entry.format, cells[1], juce::Justification::centredLeft, true);
        g.drawText(entry.reason, cells[2], juce::Justification::centredLeft, true);
        g.drawText(quarantineView::day(entry.since), cells[3], juce::Justification::centredLeft, true);
    }
    void selectedRowsChanged(int) override { selectionChanged(); }
    void selectionChanged()
    {
        const auto id = selectedId();
        retry.setEnabled(id.isNotEmpty());
        release.setEnabled(id.isNotEmpty());
        if (actions.shortcut)
        {
            const auto with = [](const juce::String& text, const juce::String& key) { return key.isEmpty() ? text : text + "  (" + key + ")"; };
            retry.setTooltip(with("Load the selected plugin once; it is released only if it loads", actions.shortcut(true)));
            release.setTooltip(with("Remove the selected plugin from quarantine without a test", actions.shortcut(false)));
        }
        if (actions.select) actions.select(id);
    }

    Actions actions;
    std::vector<ProjectSession::QuarantinedPlugin> entries;
    juce::ListBox rows;
    juce::TextButton retry, release;
};
}
