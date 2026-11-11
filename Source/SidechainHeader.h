#pragma once
#include "ChannelStrip.h"
#include "ComposerTheme.h"
#include "ProjectSession.h"

namespace composer
{
// D58: the header bar of a sidechain-capable plugin's window. A power button turns the sidechain
// on or off; the selector names the sources and opens the source/input menu. Every change goes
// through the session (one undo step each); the bar re-reads the model, so undo shows here too.
class SidechainHeader final : public juce::Component, private juce::Timer
{
public:
    SidechainHeader(ProjectSession& s, juce::ValueTree p, std::function<void()> changed)
        : session(s), plugin(std::move(p)), onChange(std::move(changed))
    {
        power.onClick = [this] { toggle(); };
        selector.setTitle("Sidechain sources");
        selector.setColour(juce::TextButton::buttonColourId, palette::field);
        selector.onClick = [this] { showSelector(); };
        addAndMakeVisible(power);
        addAndMakeVisible(selector);
        live().add(this);
        refresh();
        startTimerHz(4);
    }
    ~SidechainHeader() override { live().removeFirstMatchingValue(this); }

    // The most recently activated header still open: what the "Plugin: Sidechain…" commands target.
    static SidechainHeader* front() { return live().getLast(); }

    void toggle()
    {
        apply(session.setSidechainOn(plugin, !session.sidechainOn(plugin)));
    }
    bool canToggle() const { return session.hasSidechainSources(plugin); }

    void showSelector()
    {
        const auto sources = session.sidechainSources(plugin);
        juce::PopupMenu menu;
        menu.addSectionHeader("Sidechain sources");
        for (size_t i = 0; i < sources.size(); ++i)
        {
            const auto& source = sources[i];
            const int base = static_cast<int>(i) * 4 + 100;
            if (!source.linked)
            {
                menu.addItem(base, source.name, source.available);
                continue;
            }
            juce::PopupMenu row;
            row.addItem(base, "Linked", true, true);
            row.addItem(base + 1, "Pre-fader", true, source.preFader);
            row.addItem(base + 2, "Enabled", true, source.enabled);
            menu.addSubMenu(source.name, row, true, nullptr, true);
        }
        const auto inputs = session.sidechainInputs(plugin);
        if (inputs.size() > 1)
        {
            juce::PopupMenu choice;
            const int current = session.sidechainInput(plugin);
            for (int i = 0; i < inputs.size(); ++i) choice.addItem(10 + i, inputs[i], true, i == current);
            menu.addSeparator();
            menu.addSubMenu("Input", choice);
        }
        menu.addSeparator();
        menu.addItem(1, "None", session.hasSidechainSources(plugin));
        juce::Component::SafePointer<SidechainHeader> self(this);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&selector),
            [self, sources](int chosen)
            {
                if (self == nullptr || chosen <= 0) return;
                self->choose(chosen, sources);
            });
    }

    void resized() override
    {
        auto area = getLocalBounds().reduced(6, 4);
        power.setBounds(area.removeFromLeft(area.getHeight()));
        area.removeFromLeft(6);
        selector.setBounds(area.removeFromLeft(juce::jmin(area.getWidth(), 320)));
    }
    void paint(juce::Graphics& g) override
    {
        g.fillAll(palette::surface);
        g.setColour(palette::divider);
        g.fillRect(getLocalBounds().removeFromBottom(1));
    }

private:
    static juce::Array<SidechainHeader*>& live() { static juce::Array<SidechainHeader*> headers; return headers; }

    void handleCommandMessage(int) override
    {
        live().removeFirstMatchingValue(this);
        live().add(this);
    }

    void choose(int chosen, const std::vector<ProjectSession::SidechainSource>& sources)
    {
        if (chosen == 1) return apply(session.clearSidechain(plugin));
        if (chosen >= 10 && chosen < 100) return apply(session.setSidechainInput(plugin, chosen - 10));
        const auto index = static_cast<size_t>((chosen - 100) / 4);
        if (index >= sources.size()) return;
        const auto& source = sources[index];
        switch ((chosen - 100) % 4)
        {
            case 0:  apply(session.setSidechainSource(plugin, source.track, !source.linked)); break;
            case 1:  apply(session.setSidechainSource(plugin, source.track, true, !source.preFader, source.enabled)); break;
            default: apply(session.setSidechainSource(plugin, source.track, true, source.preFader, !source.enabled)); break;
        }
    }

    void apply(const juce::Result& result)
    {
        if (result.failed()) selector.setTooltip(result.getErrorMessage());
        refresh();
        if (onChange) onChange();
    }

    void refresh()
    {
        juce::StringArray names;
        for (const auto& source : session.sidechainSources(plugin))
            if (source.linked) names.add(source.enabled ? source.name : source.name + " (off)");
        const auto text = "Sidechain: " + (names.isEmpty() ? juce::String("none") : names.joinIntoString(", "));
        if (selector.getButtonText() != text) selector.setButtonText(text);
        power.setToggleState(session.sidechainOn(plugin), juce::dontSendNotification);
        power.setEnabled(canToggle());
    }
    void timerCallback() override { refresh(); }

    ProjectSession& session;
    juce::ValueTree plugin;
    std::function<void()> onChange;
    ChannelStrip::PowerButton power { "Sidechain power" };
    juce::TextButton selector;
};
}
