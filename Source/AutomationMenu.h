#pragma once
#include "ProjectSession.h"
#include "Commands.h"

// D61: "Automation: add {parameter}" on a channel control. A right click on a wrapped control opens
// its menu instead of starting a drag; the actions go through the session and the caller refreshes.
namespace composer::automationMenu
{
template <typename Base>
struct WithMenu : Base
{
    using Base::Base;
    std::function<void()> onAutomationMenu;
    void mouseDown(const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && onAutomationMenu) { onAutomationMenu(); return; }
        Base::mouseDown(e);
    }
    void mouseDrag(const juce::MouseEvent& e) override { if (!(e.mods.isPopupMenu() && onAutomationMenu)) Base::mouseDrag(e); }
    void mouseUp(const juce::MouseEvent& e) override { if (!(e.mods.isPopupMenu() && onAutomationMenu)) Base::mouseUp(e); }
};

inline juce::String displayName(const ProjectSession::AutomationTarget& target)
{
    return target.group == "Channel" ? target.name : target.group + juce::String::fromUTF8(" \xe2\x80\xba ") + target.name;
}

// The menu for one parameter of a channel: add (or show) its lane, add the last touched parameter,
// delete its curve. `changed` runs after any action; `shortcut` gives a command's live binding.
inline void show(ProjectSession& session, const juce::ValueTree& track, const juce::String& key, juce::Component& anchor,
                 std::function<void()> changed, std::function<void(const juce::Result&)> report,
                 std::function<juce::String(int)> shortcut = {})
{
    const auto target = session.automationTarget(track, key);
    if (!target) return;
    const auto name = displayName(*target);
    bool hasLane = false;
    for (const auto& lane : session.automationLanes(track)) hasLane |= lane.key == key;
    const bool open = hasLane && session.automationLanesShown(track);
    const auto touched = session.lastTouchedParameter();
    juce::PopupMenu menu;
    menu.addItem(1, hasLane ? "Automation: show " + name + " lane" : "Automation: add " + name, !open);
    juce::PopupMenu::Item last("Automation: add last touched parameter");
    last.itemID = 2;
    last.isEnabled = touched.has_value();
    if (shortcut) last.shortcutKeyDescription = shortcut(command::automationAddLastTouched);
    menu.addItem(std::move(last));
    menu.addItem(3, "Delete " + name + " automation", !session.automationPoints(track, key).empty());
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&anchor),
        [&session, track, key, changed, report](int chosen)
        {
            juce::Result result = juce::Result::ok();
            if (chosen == 1) result = session.addAutomationLane(track, key);
            else if (chosen == 2)
            {
                if (const auto touched = session.lastTouchedParameter()) result = session.addAutomationLane(touched->first, touched->second);
            }
            else if (chosen == 3) result = session.deleteAutomation(track, key);
            else return;
            if (report) report(result);
            if (changed) changed();
        });
}
}
