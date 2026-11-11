#pragma once
#include "ComposerTheme.h"
#include "ProjectSession.h"
#include <functional>
#include <vector>

namespace composer
{
// D98: the launch chooser over the workspace. Recent sessions on the left (the selected row carries Open and
// ×), the selected session's details and plugins on the right, the other ways in at the bottom right.
// It only reads the recent list and the files; every action goes back to its owner.
class StartupChooser final : public juce::Component, private juce::ListBoxModel
{
public:
    struct Actions
    {
        std::function<void(const juce::File&)> open, remove;
        std::function<void()> newSession, openOther, audioSettings;
    };
    StartupChooser(std::vector<ProjectSession::RecentDocument> entries, juce::File crashedDocument, Actions handlers)
        : crashed(std::move(crashedDocument)), actions(std::move(handlers))
    {
        setTitle("Choose a session");
        setInterceptsMouseClicks(true, true); // nothing underneath takes a click while it shows
        title.setText("Composer DAW", juce::dontSendNotification);
        title.setFont(style::font(16.0f).boldened());
        listCaption.setText("Recent sessions", juce::dontSendNotification);
        listCaption.setFont(style::font(11.0f));
        listCaption.setColour(juce::Label::textColourId, palette::secondary);
        for (auto* label : { &title, &listCaption }) addAndMakeVisible(*label);
        list.setModel(this);
        list.setRowHeight(rowHeight);
        list.setColour(juce::ListBox::backgroundColourId, juce::Colours::transparentBlack);
        list.setOutlineThickness(0);
        list.setTitle("Recent sessions");
        addAndMakeVisible(list);
        for (auto* button : { &audioButton, &openOtherButton, &newButton })
        {
            button->setColour(juce::TextButton::buttonColourId, palette::field);
            addAndMakeVisible(*button);
        }
        audioButton.onClick = [this] { if (actions.audioSettings) actions.audioSettings(); };
        openOtherButton.onClick = [this] { if (actions.openOther) actions.openOther(); };
        newButton.onClick = [this] { if (actions.newSession) actions.newSession(); };
        setRecents(std::move(entries));
    }
    ~StartupChooser() override { list.setModel(nullptr); }

    // Captions carry the live bindings of the commands the buttons run.
    void setButtonKeys(const juce::String& audioKey, const juce::String& openKey, const juce::String& newKey)
    {
        const auto caption = [](const juce::String& name, const juce::String& key) { return key.isEmpty() ? name : name + "  " + key; };
        audioButton.setButtonText(caption(juce::String::fromUTF8("Audio/MIDI settings…"), audioKey));
        openOtherButton.setButtonText(caption(juce::String::fromUTF8("Open…"), openKey));
        newButton.setButtonText(caption("New session", newKey));
        resized();
    }
    void setRecents(std::vector<ProjectSession::RecentDocument> updated)
    {
        const auto previous = selectedFile();
        recents = std::move(updated);
        list.updateContent();
        int row = -1;
        for (int i = 0; i < static_cast<int>(recents.size()); ++i)
            if (recents[(size_t) i].file == previous) row = i;
        // The last session is preselected unless it is the one that closed the app while loading.
        if (row < 0)
            for (int i = 0; i < static_cast<int>(recents.size()) && row < 0; ++i)
                if (recents[(size_t) i].file != crashed) row = i;
        if (row >= 0) list.selectRow(row); else { list.deselectAllRows(); selectedRowsChanged(-1); }
        list.repaint();
    }
    // The first focus: the list when there is something to open, else New session.
    void focusInitial()
    {
        if (recents.empty()) newButton.grabKeyboardFocus(); else list.grabKeyboardFocus();
    }
    juce::File selectedFile() const
    {
        const auto row = list.getSelectedRow();
        return juce::isPositiveAndBelow(row, static_cast<int>(recents.size())) ? recents[(size_t) row].file : juce::File();
    }
    bool canOpenSelected() const { return selectedFile().existsAsFile(); }
    void openSelected() { if (canOpenSelected() && actions.open) actions.open(selectedFile()); }
    void removeSelected() { if (const auto file = selectedFile(); file != juce::File() && actions.remove) actions.remove(file); }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(palette::canvas);
        const auto area = details();
        auto text = area;
        // Never squeezed: a long line wraps onto a second line when it has room, else ends in an ellipsis.
        const auto line = [&](int h, const juce::String& s, float size, juce::Colour colour, bool bold = false, int lines = 1)
        {
            g.setColour(colour);
            g.setFont(bold ? style::font(size).boldened() : style::font(size));
            g.drawFittedText(s, text.removeFromTop(h), juce::Justification::centredLeft, lines, 1.0f);
        };
        const auto file = selectedFile();
        if (file == juce::File())
        {
            line(16, recents.empty() ? "Start a new session, or open one from disk." : "Select a session.", 12.0f, palette::secondary);
            return;
        }
        const auto& recent = recents[(size_t) list.getSelectedRow()];
        line(22, file.getFileNameWithoutExtension(), 16.0f, palette::text, true);
        line(30, file.getFullPathName(), 11.0f, palette::secondary, false, 2);
        line(16, "Opened " + when(recent.opened, true), 11.0f, palette::secondary);
        text.removeFromTop(10);
        if (!file.existsAsFile()) { line(30, "Not found: the file was moved or deleted. It can only be removed from the list.", 11.0f, palette::danger, false, 2); return; }
        if (file == crashed) { line(30, "The app closed while loading this session last time.", 11.0f, palette::danger, false, 2); text.removeFromTop(4); }
        line(16, plugins.empty() ? juce::String("No plugins to load")
                                 : juce::String(plugins.size()) + (plugins.size() == 1 ? " active plugin" : " active plugins"),
             11.0f, palette::secondary);
        constexpr int shown = 12;
        for (int i = 0; i < std::min(static_cast<int>(plugins.size()), shown); ++i)
        {
            auto row = text.removeFromTop(22);
            const auto& entry = plugins[(size_t) i];
            g.setFont(style::font(10.0f));
            g.setColour(palette::secondary);
            const int placeWidth = juce::roundToInt(juce::TextLayout::getStringWidth(style::font(10.0f), entry.place)) + 4;
            g.drawText(entry.place, row.removeFromRight(std::min(placeWidth, row.getWidth() / 2)), juce::Justification::centredRight, true);
            g.setFont(style::font(12.0f));
            g.setColour(palette::text);
            g.drawText(entry.plugin, row, juce::Justification::centredLeft, true);
        }
        if (static_cast<int>(plugins.size()) > shown)
            line(22, juce::String::fromUTF8("… and ") + juce::String(static_cast<int>(plugins.size()) - shown) + " more", 12.0f, palette::secondary);
    }
    void resized() override
    {
        auto area = content();
        title.setBounds(area.removeFromTop(22));
        area.removeFromTop(16);
        auto footer = area.removeFromBottom(24);
        area.removeFromBottom(16);
        auto left = area.removeFromLeft(listWidth);
        listCaption.setBounds(left.removeFromTop(18).withTrimmedLeft(8));
        list.setBounds(left);
        for (auto* button : { &newButton, &openOtherButton, &audioButton })
        {
            const int width = juce::roundToInt(juce::TextLayout::getStringWidth(style::font(), button->getButtonText())) + 24;
            button->setBounds(footer.removeFromRight(width));
            footer.removeFromRight(8);
        }
    }

    // Shared with the checks: the row and details geometry.
    static constexpr int rowHeight = 34, listWidth = 400, contentWidth = 700;
    juce::ListBox list;

private:
    juce::Rectangle<int> content() const
    {
        const int height = 22 + 16 + 18 + ProjectSession::maximumRecentDocuments * rowHeight + 16 + 24;
        return getLocalBounds().withSizeKeepingCentre(std::min(contentWidth, getWidth() - 32), std::min(height, getHeight() - 32));
    }
    juce::Rectangle<int> details() const
    {
        auto area = content().withTrimmedTop(22 + 16).withTrimmedBottom(24 + 16);
        return area.withTrimmedLeft(listWidth + 20);
    }
    // "Today 09:42", "Yesterday 18:05", "8 Nov"; the details line adds the time and, for another year, the year.
    static juce::String when(juce::Time time, bool full)
    {
        if (time.toMilliseconds() <= 0) return "unknown";
        const auto now = juce::Time::getCurrentTime();
        const auto dayOf = [](juce::Time t) { return t.getYear() * 400 + t.getDayOfYear(); };
        const auto clock = time.formatted("%H:%M");
        if (dayOf(time) == dayOf(now)) return (full ? "today " : "Today ") + clock;
        if (dayOf(time) == dayOf(now - juce::RelativeTime::days(1))) return (full ? "yesterday " : "Yesterday ") + clock;
        const auto date = juce::String(time.getDayOfMonth()) + " " + time.getMonthName(true)
                        + (time.getYear() != now.getYear() || full ? " " + juce::String(time.getYear()) : juce::String());
        return full ? date + " " + clock : date;
    }

    struct Row final : juce::Component
    {
        explicit Row(StartupChooser& o) : owner(o)
        {
            open.setColour(juce::TextButton::buttonColourId, palette::content);
            open.setTitle("Open session");
            open.onClick = [this] { owner.list.selectRow(row); owner.openSelected(); };
            remove.onClick = [this] { owner.list.selectRow(row); owner.removeSelected(); };
            remove.setTooltip("Remove from list (the file is kept)");
            for (auto* button : std::initializer_list<juce::Component*> { &open, &remove }) { button->setWantsKeyboardFocus(false); addChildComponent(*button); }
        }
        void update(int index, bool selected)
        {
            row = index;
            isSelected = selected;
            const bool valid = juce::isPositiveAndBelow(row, static_cast<int>(owner.recents.size()));
            exists = valid && owner.recents[(size_t) row].file.existsAsFile();
            open.setVisible(valid && selected && exists);
            remove.setVisible(valid && (selected || !exists));
            setTitle(valid ? owner.recents[(size_t) row].file.getFileNameWithoutExtension() : juce::String());
            repaint();
        }
        void paint(juce::Graphics& g) override
        {
            if (!juce::isPositiveAndBelow(row, static_cast<int>(owner.recents.size()))) return;
            const auto& recent = owner.recents[(size_t) row];
            auto area = getLocalBounds().reduced(0, 1);
            if (isSelected)
            {
                g.setColour(palette::surface);
                g.fillRoundedRectangle(area.toFloat(), 2.0f);
                g.setColour(palette::accent.withAlpha(0.8f));
                g.drawRoundedRectangle(area.toFloat().reduced(0.75f), 2.0f, 1.5f);
            }
            auto text = area.reduced(8, 2).withTrimmedRight(18 + 6 + (open.isVisible() ? open.getWidth() + 6 : 0));
            if (!isSelected)
            {
                const auto date = when(recent.opened, false);
                g.setFont(style::font(10.0f));
                g.setColour(palette::secondary);
                const int width = juce::roundToInt(juce::TextLayout::getStringWidth(style::font(10.0f), date)) + 6;
                g.drawText(date, text.removeFromRight(width), juce::Justification::centredRight, false);
            }
            const auto name = recent.file.getFileNameWithoutExtension() + (exists ? juce::String() : " (Not found)");
            g.setFont(style::font(12.0f));
            g.setColour(exists ? palette::text : palette::disabled);
            g.drawText(name, text.removeFromTop(text.getHeight() / 2 + 1), juce::Justification::bottomLeft, true);
            g.setFont(style::font(10.0f));
            g.setColour(palette::secondary);
            g.drawText(recent.file.getFullPathName(), text, juce::Justification::topLeft, true);
        }
        void resized() override
        {
            auto area = getLocalBounds().reduced(8, 0);
            remove.setBounds(area.removeFromRight(18).withSizeKeepingCentre(18, 18));
            area.removeFromRight(6);
            open.setBounds(area.removeFromRight(68).withSizeKeepingCentre(68, 22));
        }
        void mouseDown(const juce::MouseEvent& e) override { owner.list.selectRowsBasedOnModifierKeys(row, e.mods, false); }
        void mouseDoubleClick(const juce::MouseEvent&) override { owner.list.selectRow(row); owner.openSelected(); }
        StartupChooser& owner;
        int row = -1;
        bool isSelected = false, exists = false;
        juce::TextButton open { juce::String::fromUTF8("Open ↩") };
        style::ToolButton remove { style::Icon::close, "Remove from list" };
    };

    int getNumRows() override { return static_cast<int>(recents.size()); }
    void paintListBoxItem(int, juce::Graphics&, int, int, bool) override {}
    juce::Component* refreshComponentForRow(int row, bool selected, juce::Component* existing) override
    {
        auto* component = dynamic_cast<Row*>(existing);
        if (component == nullptr) { delete existing; component = new Row(*this); }
        component->update(row, selected);
        return component;
    }
    void selectedRowsChanged(int) override
    {
        const auto file = selectedFile();
        plugins = file.existsAsFile() ? ProjectSession::activePlugins(file) : std::vector<ProjectSession::PluginPlace> {};
        repaint();
    }
    void returnKeyPressed(int) override { openSelected(); }
    void deleteKeyPressed(int) override { removeSelected(); }
    void backgroundClicked(const juce::MouseEvent&) override {}
    void paintOverChildren(juce::Graphics& g) override
    {
        if (!recents.empty()) return;
        g.setColour(palette::secondary);
        g.setFont(style::font(12.0f));
        g.drawText("No recent sessions", list.getBounds().removeFromTop(rowHeight).withTrimmedLeft(8), juce::Justification::centredLeft, false);
    }

    std::vector<ProjectSession::RecentDocument> recents;
    std::vector<ProjectSession::PluginPlace> plugins;
    juce::File crashed;
    Actions actions;
    juce::Label title, listCaption;
    juce::TextButton audioButton { juce::String::fromUTF8("Audio/MIDI settings…") }, openOtherButton { juce::String::fromUTF8("Open…") },
        newButton { "New session" };
};

// D98: Settings › Startup, one row of three segments.
class StartupModeChoice final : public juce::Component
{
public:
    using Mode = ProjectSession::StartupMode;
    StartupModeChoice(Mode current, std::function<void(Mode)> changed) : onChange(std::move(changed))
    {
        setTitle("Startup");
        for (int i = 0; i < 3; ++i)
        {
            auto& button = segments[i];
            button.setConnectedEdges((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0));
            button.setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
            button.setColour(juce::TextButton::buttonOnColourId, palette::field);
            button.onClick = [this, i] { select(modes[i]); if (onChange) onChange(modes[i]); };
            addAndMakeVisible(button);
        }
        select(current);
    }
    void select(Mode mode)
    {
        for (int i = 0; i < 3; ++i) segments[i].setToggleState(modes[i] == mode, juce::dontSendNotification);
    }
    void resized() override
    {
        auto area = getLocalBounds();
        const int each = area.getWidth() / 3;
        for (int i = 0; i < 3; ++i) segments[i].setBounds(i < 2 ? area.removeFromLeft(each) : area);
    }
    juce::TextButton segments[3] { juce::TextButton("Show chooser"), juce::TextButton("Reopen last"), juce::TextButton("Start empty") };

private:
    static constexpr Mode modes[3] { Mode::chooser, Mode::reopenLast, Mode::empty };
    std::function<void(Mode)> onChange;
};
}
