#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace composer::menuAnchor
{
// F04: every menu opens under the control that asked for it, or at the pointer when none applies.
// Controls that open a host menu carry a kind tag, so a shortcut can find the selected track's one.
inline const juce::Identifier kindProperty { "menuControl" };

inline void mark(juce::Component& control, const juce::String& kind) { control.getProperties().set(kindProperty, kind); }

// Showing and not clipped away by any parent (a scrolled viewport or a collapsed panel).
inline bool onScreen(const juce::Component& control)
{
    if (!control.isShowing()) return false;
    auto area = control.getLocalBounds();
    for (auto* child = &control; auto* parent = child->getParentComponent(); child = parent)
    {
        area = parent->getLocalArea(child, area).getIntersection(parent->getLocalBounds());
        if (area.isEmpty()) return false;
    }
    return !area.isEmpty();
}

inline juce::Component* find(juce::Component& root, const juce::String& kind)
{
    if (root.getProperties()[kindProperty].toString() == kind && onScreen(root)) return &root;
    for (auto* child : root.getChildren())
        if (auto* found = find(*child, kind)) return found;
    return nullptr;
}

// A control that runs a registry command which opens a menu names itself as that menu's anchor for
// the duration of the call, so the menu opens beside it rather than beside the inspector's copy.
inline juce::Component::SafePointer<juce::Component>& requested()
{
    static juce::Component::SafePointer<juce::Component> anchor;
    return anchor;
}
struct ScopedAnchor
{
    explicit ScopedAnchor(juce::Component& control) : previous(requested()) { requested() = &control; }
    ~ScopedAnchor() { requested() = previous; }
    juce::Component::SafePointer<juce::Component> previous;
};

// The control under the pointer: menu buttons are pointer-only, so during their click this is the button.
inline juce::Component* clicked() { return juce::Desktop::getInstance().getMainMouseSource().getComponentUnderMouse(); }

inline juce::Rectangle<int> area(const juce::Component* anchor)
{
    if (anchor != nullptr && onScreen(*anchor)) return anchor->getScreenBounds();
    return juce::Rectangle<int>(1, 1).withPosition(juce::Desktop::getMousePosition());
}

// A screen area rather than an attached target: a strip rebuilt while the menu is open must not dismiss it.
inline juce::PopupMenu::Options options(const juce::Component* anchor)
{
    return juce::PopupMenu::Options().withTargetScreenArea(area(anchor));
}
} // namespace composer::menuAnchor
