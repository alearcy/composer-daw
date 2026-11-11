#pragma once
#include "MenuAnchor.h"

namespace composer
{
// F04: menus open under the control that asked for them, or at the pointer.
inline void checkMenuAnchoring()
{
    juce::Component window, viewport, content, control, hidden;
    window.setBounds(100, 100, 400, 300);
    viewport.setBounds(0, 0, 400, 100);
    content.setBounds(0, 0, 400, 600);
    control.setBounds(10, 20, 80, 24);
    hidden.setBounds(10, 400, 80, 24); // scrolled out of the viewport
    content.addAndMakeVisible(control);
    content.addAndMakeVisible(hidden);
    viewport.addAndMakeVisible(content);
    window.addAndMakeVisible(viewport);
    window.addToDesktop(0);
    window.setVisible(true);
    menuAnchor::mark(control, "sends");
    menuAnchor::mark(hidden, "output");

    // The real mouse may move during the run, so read the pointer around each call, not once.
    const auto atPointer = [](auto get)
    {
        const auto before = juce::Desktop::getMousePosition();
        const juce::Rectangle<int> result = get();
        const auto after = juce::Desktop::getMousePosition();
        return result.getWidth() == 1 && result.getHeight() == 1
            && (result.getPosition() == before || result.getPosition() == after);
    };
    require(menuAnchor::find(window, "sends") == &control, "A tagged control on screen is found by kind");
    require(menuAnchor::find(window, "output") == nullptr, "A control clipped by its viewport is not an anchor");
    require(menuAnchor::area(&control) == control.getScreenBounds(), "A menu opens on the clicked control's screen area");
    require(menuAnchor::options(&control).getTargetScreenArea() == control.getScreenBounds(), "Options target the control area");
    require(atPointer([&] { return menuAnchor::area(&hidden); }), "A clipped anchor falls back to the pointer");
    require(atPointer([] { return menuAnchor::area(nullptr); }), "No anchor opens at the pointer");
    window.setVisible(false);
    require(menuAnchor::find(window, "sends") == nullptr && atPointer([&] { return menuAnchor::area(&control); }),
            "A hidden window offers no anchor");
    window.removeFromDesktop();
}
} // namespace composer
