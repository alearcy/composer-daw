#pragma once
#include "ComposerTheme.h"
#include <juce_gui_extra/juce_gui_extra.h>
#include <optional>

namespace composer
{
// D91: a viewport's own always-visible scroll bars with zoom buttons at their ends: horizontal −/+
// at the right of the horizontal bar, vertical −/+ stacked at the bottom of the vertical bar, the
// corner between them empty unless the owner places one control there (D05: the arrangement's waveform
// zoom). The viewport keeps plain wheel and trackpad scrolling; ⌘-wheel zooms
// horizontally and ⌘⇧-wheel vertically. The owner decides what a zoom step means.
class ZoomScrollBars final : private juce::ScrollBar::Listener, private juce::ComponentListener
{
public:
    static constexpr int thickness = 14, gap = 3;
    // vertical, in, and the anchor in viewport coordinates (the pointer for the wheel).
    std::function<void(bool vertical, bool in, std::optional<juce::Point<int>> anchor)> onZoom;

    ZoomScrollBars(juce::Component& parent, juce::Viewport& v, const juce::String& surface) : viewport(v)
    {
        viewport.setScrollBarsShown(false, false, true, true);
        for (auto* bar : { &horizontal, &vertical })
        {
            bar->setAutoHide(false);
            bar->addListener(this);
            parent.addAndMakeVisible(*bar);
        }
        const std::array<std::pair<style::ToolButton*, juce::String>, 4> buttons {
            { { &horizontalOut, "Zoom " + surface + " out" }, { &horizontalIn, "Zoom " + surface + " in" },
              { &verticalOut, "Zoom " + surface + " vertically out" }, { &verticalIn, "Zoom " + surface + " vertically in" } } };
        for (const auto& [button, title] : buttons)
        {
            button->setTitle(title);
            button->setTooltip(title);
            button->setMouseClickGrabsKeyboardFocus(false);
            button->setWantsKeyboardFocus(false);
            parent.addAndMakeVisible(*button);
        }
        horizontalOut.onClick = [this] { zoom(false, false, {}); };
        horizontalIn.onClick = [this] { zoom(false, true, {}); };
        verticalOut.onClick = [this] { zoom(true, false, {}); };
        verticalIn.onClick = [this] { zoom(true, true, {}); };
    }
    ~ZoomScrollBars() override { if (content) content->removeComponentListener(this); }
    // A control the owner shows in the corner between the bars; laid out by layout().
    void setCorner(juce::Component* control) { corner = control; }

    // `area` holds the viewport and both bars; the viewport takes all of it but the bar strips.
    void layout(juce::Rectangle<int> area)
    {
        viewport.setBounds(area.withTrimmedRight(thickness).withTrimmedBottom(thickness));
        if (corner != nullptr) corner->setBounds(area.getRight() - thickness, area.getBottom() - thickness, thickness, thickness);
        auto bottom = area.removeFromBottom(thickness).withTrimmedRight(thickness);
        // A gap keeps the buttons apart from each other and from the bar's end.
        horizontalIn.setBounds(bottom.removeFromRight(thickness));
        bottom.removeFromRight(gap);
        horizontalOut.setBounds(bottom.removeFromRight(thickness));
        bottom.removeFromRight(gap);
        horizontal.setBounds(bottom);
        auto right = area.removeFromRight(thickness);
        verticalIn.setBounds(right.removeFromBottom(thickness));
        right.removeFromBottom(gap);
        verticalOut.setBounds(right.removeFromBottom(thickness));
        right.removeFromBottom(gap);
        vertical.setBounds(right);
        update();
    }
    // The horizontal strip (bar and its buttons), for owners that paint over their children.
    juce::Rectangle<int> horizontalStrip() const { return horizontal.getBounds().getUnion(horizontalIn.getBounds()); }
    // Re-reads the content size and view position; also called when the content moves or resizes.
    void update()
    {
        if (content != viewport.getViewedComponent())
        {
            if (content) content->removeComponentListener(this);
            content = viewport.getViewedComponent();
            if (content) content->addComponentListener(this);
        }
        if (!content) return;
        horizontal.setRangeLimits(0, content->getWidth(), juce::dontSendNotification);
        horizontal.setCurrentRange(viewport.getViewPositionX(), viewport.getViewWidth(), juce::dontSendNotification);
        vertical.setRangeLimits(0, content->getHeight(), juce::dontSendNotification);
        vertical.setCurrentRange(viewport.getViewPositionY(), viewport.getViewHeight(), juce::dontSendNotification);
    }
    // The viewport forwards its wheel here first; true means the wheel zoomed instead of scrolling.
    bool wheel(const juce::MouseEvent& e, const juce::MouseWheelDetails& details)
    {
        if (!e.mods.isCommandDown()) return false;
        // macOS may turn a shifted wheel into a horizontal one; either axis carries the step.
        accumulated += details.deltaY != 0.0f ? details.deltaY : details.deltaX;
        const bool verticalZoom = e.mods.isShiftDown();
        // Trackpads send many small deltas: they add up to whole steps.
        constexpr float step = 0.05f;
        while (std::abs(accumulated) >= step)
        {
            zoom(verticalZoom, accumulated > 0, e.getPosition());
            accumulated -= std::copysign(step, accumulated);
        }
        return true;
    }

private:
    void zoom(bool verticalZoom, bool in, std::optional<juce::Point<int>> anchor) { if (onZoom) onZoom(verticalZoom, in, anchor); }
    void scrollBarMoved(juce::ScrollBar* bar, double start) override
    {
        const auto position = juce::roundToInt(start);
        if (bar == &horizontal) viewport.setViewPosition(position, viewport.getViewPositionY());
        else viewport.setViewPosition(viewport.getViewPositionX(), position);
    }
    void componentMovedOrResized(juce::Component&, bool, bool) override { update(); }

    juce::Viewport& viewport;
    juce::Component::SafePointer<juce::Component> content;
    juce::Component* corner = nullptr;
    juce::ScrollBar horizontal { false }, vertical { true };
    style::ToolButton horizontalOut { style::Icon::minus, "Zoom out" }, horizontalIn { style::Icon::plus, "Zoom in" },
        verticalOut { style::Icon::minus, "Zoom vertically out" }, verticalIn { style::Icon::plus, "Zoom vertically in" };
    float accumulated = 0;
};
}
