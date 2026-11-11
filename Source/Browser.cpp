#include "Browser.h"
#include "Commands.h"

namespace composer
{
namespace
{
constexpr int segmentCommands[] { command::browserTracks, command::browserRacks, command::browserPlugins };
}

Browser::Browser(ProjectSession& owner)
    : session(owner), trackList(owner, PresetList::Library::tracks), rackList(owner, PresetList::Library::racks), plugins_(owner)
{
    setTitle("Browser");
    const auto view = session.browserView();
    width = view.width;
    for (int i = 0; i < 3; ++i)
    {
        auto& button = segmentButtons[i];
        button.setTitle("Browser: " + button.getButtonText());
        button.setClickingTogglesState(false);
        button.setColour(juce::TextButton::buttonColourId, juce::Colours::transparentBlack);
        button.setColour(juce::TextButton::buttonOnColourId, palette::content);
        button.setColour(juce::TextButton::textColourOffId, palette::text);
        button.setColour(juce::TextButton::textColourOnId, foregroundOn(palette::content));
        button.setConnectedEdges((i > 0 ? juce::Button::ConnectedOnLeft : 0) | (i < 2 ? juce::Button::ConnectedOnRight : 0));
        button.onClick = [this, i] { if (onCommand) onCommand(segmentCommands[i]); };
        addAndMakeVisible(button);
    }
    closeButton.onClick = [this] { if (onCommand) onCommand(command::showBrowser); };
    addAndMakeVisible(closeButton);
    addAndMakeVisible(grip);
    for (auto* list : { static_cast<juce::Component*>(&trackList), static_cast<juce::Component*>(&rackList), static_cast<juce::Component*>(&plugins_) })
        addChildComponent(list);
    setSegment(static_cast<Segment>(view.segment));
    updateHints();
}

void Browser::setSegment(Segment next)
{
    shown = next;
    trackList.setVisible(shown == tracks);
    rackList.setVisible(shown == racks);
    plugins_.setVisible(shown == plugins);
    for (int i = 0; i < 3; ++i) segmentButtons[i].setToggleState(i == shown, juce::dontSendNotification);
    session.setBrowserView({ width, shown });
    repaint();
}

void Browser::rescan()
{
    trackList.rescan();
    rackList.rescan();
    plugins_.rescan();
}

void Browser::updateHints()
{
    const auto hint = [this](int id) { return commandShortcut ? withShortcut({}, commandShortcut(id)) : juce::String(); };
    for (int i = 0; i < 3; ++i) segmentButtons[i].setTooltip("Browser: " + segmentButtons[i].getButtonText() + hint(segmentCommands[i]));
    closeButton.setTooltip("Close browser" + hint(command::showBrowser));
}

void Browser::paint(juce::Graphics& g)
{
    g.setColour(palette::surface);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 2.0f);
    g.setColour(palette::text);
    g.setFont(style::font(12.0f).boldened());
    g.drawText("Browser", 10, 0, getWidth() - 50, headerHeight, juce::Justification::centredLeft, false);
    // The segments sit on one recessed field, like the board's segmented control.
    g.setColour(palette::field);
    g.fillRoundedRectangle(juce::Rectangle<int>(8, headerHeight, getWidth() - 16, segmentHeight).toFloat(), 2.0f);
}

void Browser::resized()
{
    closeButton.setBounds(getWidth() - 30, (headerHeight - 24) / 2, 24, 24);
    auto segments = juce::Rectangle<int>(8, headerHeight, getWidth() - 16, segmentHeight).reduced(1);
    const int each = segments.getWidth() / 3;
    for (int i = 0; i < 3; ++i) segmentButtons[i].setBounds(i < 2 ? segments.removeFromLeft(each) : segments);
    const auto area = getLocalBounds().withTrimmedTop(headerHeight + segmentHeight + 8);
    for (auto* list : { static_cast<juce::Component*>(&trackList), static_cast<juce::Component*>(&rackList), static_cast<juce::Component*>(&plugins_) })
        list->setBounds(area);
    grip.setBounds(0, 0, edge, getHeight());
    grip.toFront(false);
}

void Browser::Grip::paint(juce::Graphics& g)
{
    g.setColour(palette::divider);
    g.fillRoundedRectangle(1.0f, getHeight() * 0.5f - 16.0f, 3.0f, 32.0f, 1.5f);
}

void Browser::Grip::mouseDrag(const juce::MouseEvent& event)
{
    // The dock grows to the left: dragging the left edge left widens it.
    browser.width = juce::jlimit(minimumWidth, maximumWidth, start - event.getDistanceFromDragStartX());
    if (browser.onLayoutChanged) browser.onLayoutChanged();
}

void Browser::Grip::mouseUp(const juce::MouseEvent&) { browser.session.setBrowserView({ browser.width, browser.shown }); }
}
