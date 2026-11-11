#pragma once
#include "ComposerTheme.h"
#include <functional>

namespace composer
{
// The installed plugins with a search over name and maker, in a call-out. Every place that picks a
// plugin or an instrument from a list uses it: rack nodes, insert slots, sends, Monitor FX, FX 1.
class PluginPicker final : public juce::Component, private juce::ListBoxModel
{
public:
    using Choose = std::function<void(const juce::PluginDescription&)>;

    PluginPicker(const juce::String& title, juce::Array<juce::PluginDescription> plugins, const juce::String& kind,
                 const juce::String& note, const juce::String& confirm, Choose chosen)
        : all(std::move(plugins)), kindName(kind), onChoose(std::move(chosen))
    {
        setTitle(title);
        heading.setText(title, juce::dontSendNotification);
        heading.setFont(style::font(12.0f).boldened());
        addAndMakeVisible(heading);
        search.setTitle("Search plugins");
        search.setTextToShowWhenEmpty("Search plugins", palette::secondary);
        search.onTextChange = [this] { filter(); };
        search.onReturnKey = [this] { choose(); };
        search.onEscapeKey = [this] { close(); };
        addAndMakeVisible(search);
        caption.setColour(juce::Label::textColourId, palette::secondary);
        caption.setFont(style::font(10.0f));
        addAndMakeVisible(caption);
        list.setModel(this);
        list.setRowHeight(22);
        list.setTitle(kind);
        list.setColour(juce::ListBox::backgroundColourId, palette::surface);
        addAndMakeVisible(list);
        footer.setText(note, juce::dontSendNotification);
        footer.setColour(juce::Label::textColourId, palette::secondary);
        footer.setFont(style::font(10.0f));
        addAndMakeVisible(footer);
        cancel.onClick = [this] { close(); };
        addAndMakeVisible(cancel);
        accept.setButtonText(confirm);
        accept.onClick = [this] { choose(); };
        addAndMakeVisible(accept);
        filter();
        setSize(320, 330);
    }
    // Opens the picker in a call-out pointing at screenArea; returns it while it is shown.
    static juce::Component::SafePointer<juce::Component> launch(std::unique_ptr<PluginPicker> picker, juce::Rectangle<int> screenArea)
    {
        juce::Component::SafePointer<juce::Component> shown(picker.get());
        juce::CallOutBox::launchAsynchronously(std::move(picker), screenArea, nullptr);
        return shown;
    }
    // A menu's "Search…" item opens the picker where that item was clicked.
    static juce::Rectangle<int> atPointer()
    {
        return juce::Rectangle<int>(1, 1).withPosition(juce::Desktop::getInstance().getMousePosition());
    }
    void resized() override
    {
        auto area = getLocalBounds().reduced(12);
        heading.setBounds(area.removeFromTop(18));
        area.removeFromTop(8);
        search.setBounds(area.removeFromTop(24));
        area.removeFromTop(6);
        caption.setBounds(area.removeFromTop(14));
        auto buttons = area.removeFromBottom(24);
        accept.setBounds(buttons.removeFromRight(76));
        buttons.removeFromRight(6);
        cancel.setBounds(buttons.removeFromRight(70));
        area.removeFromBottom(6);
        footer.setBounds(area.removeFromBottom(28));
        list.setBounds(area);
    }
    void visibilityChanged() override { if (isShowing()) search.grabKeyboardFocus(); }
    int getNumRows() override { return shown.size(); }
    void paintListBoxItem(int row, juce::Graphics& g, int width, int height, bool selected) override
    {
        if (!juce::isPositiveAndBelow(row, shown.size())) return;
        const auto& plugin = shown.getReference(row);
        if (selected) g.fillAll(palette::content);
        const auto detail = plugin.manufacturerName + juce::String::fromUTF8(" · ") + (plugin.pluginFormatName == "AudioUnit" ? juce::String("AU") : plugin.pluginFormatName);
        g.setFont(style::font(10.0f));
        g.setColour(selected ? palette::text : palette::secondary);
        const int detailWidth = juce::roundToInt(juce::TextLayout::getStringWidth(style::font(10.0f), detail)) + 8;
        g.drawText(detail, width - detailWidth - 8, 0, detailWidth, height, juce::Justification::centredRight, false);
        g.setFont(style::font(12.0f));
        g.setColour(palette::text);
        g.drawText(plugin.name, 8, 0, width - detailWidth - 20, height, juce::Justification::centredLeft, true);
    }
    void listBoxItemDoubleClicked(int, const juce::MouseEvent&) override { choose(); }
    void returnKeyPressed(int) override { choose(); }
    bool keyPressed(const juce::KeyPress& key) override
    {
        if (key == juce::KeyPress::downKey || key == juce::KeyPress::upKey)
        {
            const int step = key == juce::KeyPress::downKey ? 1 : -1;
            list.selectRow(juce::jlimit(0, std::max(0, shown.size() - 1), list.getSelectedRow() + step));
            return true;
        }
        return false;
    }
    void choose()
    {
        const int row = list.getSelectedRow();
        if (!juce::isPositiveAndBelow(row, shown.size())) return;
        // The call-out may delete this picker once dismissed: keep what the choice needs first.
        const auto plugin = shown[row];
        const auto chosen = onChoose;
        close();
        if (chosen) chosen(plugin);
    }
    void close()
    {
        if (auto* box = findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
    }
    int rows() const { return shown.size(); }
    void setSearch(const juce::String& text) { search.setText(text, false); filter(); }
    void selectRow(int row) { list.selectRow(row); }

private:
    void filter()
    {
        shown.clear();
        const auto query = search.getText().trim();
        for (const auto& plugin : all)
            if (query.isEmpty() || plugin.name.containsIgnoreCase(query) || plugin.manufacturerName.containsIgnoreCase(query)) shown.add(plugin);
        caption.setText(all.isEmpty() ? "No " + kindName.toLowerCase() + " discovered: scan plugins in Settings"
                                      : kindName + juce::String::fromUTF8(" · ") + juce::String(shown.size()) + " of " + juce::String(all.size()) + " installed",
                        juce::dontSendNotification);
        list.updateContent();
        list.selectRow(shown.isEmpty() ? -1 : 0);
        accept.setEnabled(!shown.isEmpty());
    }
    juce::Array<juce::PluginDescription> all, shown;
    juce::String kindName;
    Choose onChoose;
    juce::Label heading, caption, footer;
    juce::TextEditor search;
    juce::ListBox list;
    juce::TextButton cancel { "Cancel" }, accept;
};
}
