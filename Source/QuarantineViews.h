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
    QuarantineNotice(std::vector<ProjectSession::QuarantinedSlot> found, std::function<void()> showList, std::function<void()> close)
        : slots(std::move(found)), dismiss(std::move(close))
    {
        setTitle("Quarantined plugins");
        setWantsKeyboardFocus(true);
        juce::StringArray names;
        for (const auto& slot : slots) names.addIfNotAlreadyThere(slot.plugin);
        heading = juce::String(names.size()) + (names.size() == 1 ? " plugin is quarantined" : " plugins are quarantined");
        list.setButtonText(juce::String::fromUTF8("Show quarantined plugins…"));
        list.onClick = [this, show = std::move(showList)] { const auto done = dismiss; if (show) show(); if (done) done(); };
        proceed.setButtonText(juce::String::fromUTF8("Continue ↩"));
        proceed.setColour(juce::TextButton::buttonColourId, palette::content);
        proceed.onClick = [this] { const auto done = dismiss; if (done) done(); };
        for (auto* button : { &list, &proceed }) { button->setWantsKeyboardFocus(false); addAndMakeVisible(*button); }
    }
    static constexpr int shown = 12;
    juce::Rectangle<int> box() const
    {
        const int rows = std::min(static_cast<int>(slots.size()), shown) + (static_cast<int>(slots.size()) > shown ? 1 : 0);
        return getLocalBounds().withSizeKeepingCentre(std::min(560, getWidth() - 24), 16 + 24 + 8 + 40 + 12 + 18 + rows * 22 + 16 + 24 + 16);
    }
    void resized() override
    {
        auto buttons = box().reduced(16).removeFromBottom(24);
        proceed.setBounds(buttons.removeFromRight(96));
        buttons.removeFromRight(8);
        list.setBounds(buttons.removeFromRight(190));
    }
    void paint(juce::Graphics& g) override
    {
        const auto frame = box();
        g.setColour(palette::surface);
        g.fillRect(frame);
        g.setColour(palette::divider);
        g.drawRect(frame, 1);
        auto area = frame.reduced(16);
        auto title = area.removeFromTop(24);
        style::drawIcon(g, style::Icon::warning, title.removeFromLeft(16).withSizeKeepingCentre(16, 16).toFloat(), palette::danger);
        title.removeFromLeft(8);
        g.setColour(palette::text);
        g.setFont(style::font(style::metrics::heading).boldened());
        g.drawText(heading, title, juce::Justification::centredLeft, true);
        area.removeFromTop(8);
        g.setColour(palette::secondary);
        g.setFont(style::font());
        g.drawFittedText("They were not loaded. Their settings, automation and routing are kept and saved with the project. "
                         "Effects pass audio through; instruments are silent.", area.removeFromTop(40), juce::Justification::topLeft, 2, 1.0f);
        area.removeFromTop(12);
        const auto columns = [](juce::Rectangle<int> row)
        {
            row = row.reduced(8, 0);
            std::array<juce::Rectangle<int>, 3> cells;
            cells[0] = row.removeFromLeft(150); row.removeFromLeft(12);
            cells[1] = row.removeFromLeft(170); row.removeFromLeft(12);
            cells[2] = row;
            return cells;
        };
        g.setFont(style::font(style::metrics::small));
        const auto heads = columns(area.removeFromTop(18));
        const char* const captions[] { "PLUGIN", "PLACE", "REASON" };
        for (size_t i = 0; i < 3; ++i) g.drawText(captions[i], heads[i], juce::Justification::centredLeft, true);
        g.setFont(style::font());
        for (int i = 0; i < std::min(static_cast<int>(slots.size()), shown); ++i)
        {
            const auto cells = columns(area.removeFromTop(22));
            const auto& slot = slots[static_cast<size_t>(i)];
            g.setColour(palette::danger);    g.drawText(slot.plugin, cells[0], juce::Justification::centredLeft, true);
            g.setColour(palette::text);      g.drawText(slot.place, cells[1], juce::Justification::centredLeft, true);
            g.setColour(palette::secondary); g.drawText(slot.reason, cells[2], juce::Justification::centredLeft, true);
        }
        if (static_cast<int>(slots.size()) > shown)
        {
            g.setColour(palette::secondary);
            g.drawText(juce::String::fromUTF8("… and ") + juce::String(static_cast<int>(slots.size()) - shown) + " more",
                       area.removeFromTop(22).reduced(8, 0), juce::Justification::centredLeft, true);
        }
    }
    void mouseDown(const juce::MouseEvent& event) override
    {
        if (!box().contains(event.getPosition())) { const auto done = dismiss; if (done) done(); }
    }
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key.getKeyCode() != juce::KeyPress::returnKey && key.getKeyCode() != juce::KeyPress::escapeKey) return true; // modal while shown
        const auto done = dismiss;
        if (done) done();
        return true;
    }
    const std::vector<ProjectSession::QuarantinedSlot>& listed() const { return slots; }

private:
    std::vector<ProjectSession::QuarantinedSlot> slots;
    std::function<void()> dismiss;
    juce::String heading;
    juce::TextButton list, proceed;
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
