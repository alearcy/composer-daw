#include "Browser.h"
#include "Commands.h"

namespace composer
{
namespace
{
constexpr int segmentCommands[] { command::browserTracks, command::browserRacks, command::browserPlugins, command::browserAudio };
}

Browser::Browser(ProjectSession& owner)
    : session(owner), trackList(owner, PresetList::Library::tracks), rackList(owner, PresetList::Library::racks), plugins_(owner), audio_(owner)
{
    setTitle("Browser");
    const auto view = session.browserView();
    width = view.width;
    for (int i = 0; i < segments.size(); ++i) segments.segment(i).setTitle("Browser: " + segments.segment(i).getButtonText());
    segments.onSelect = [this](int i) { if (onCommand) onCommand(segmentCommands[i]); };
    addAndMakeVisible(segments);
    closeButton.onClick = [this] { if (onCommand) onCommand(command::showBrowser); };
    addAndMakeVisible(closeButton);
    addAndMakeVisible(grip);
    for (auto* list : { static_cast<juce::Component*>(&trackList), static_cast<juce::Component*>(&rackList), static_cast<juce::Component*>(&plugins_), static_cast<juce::Component*>(&audio_) })
        addChildComponent(list);
    setSegment(static_cast<Segment>(juce::jlimit(0, static_cast<int>(audio), view.segment)));
    updateHints();
}

void Browser::setSegment(Segment next)
{
    shown = next;
    trackList.setVisible(shown == tracks);
    rackList.setVisible(shown == racks);
    plugins_.setVisible(shown == plugins);
    audio_.setVisible(shown == audio);
    segments.setSelected(shown);
    session.setBrowserView({ width, shown });
    repaint();
}

void Browser::rescan()
{
    trackList.rescan();
    rackList.rescan();
    plugins_.rescan();
    audio_.rescan();
}

void Browser::updateHints()
{
    const auto hint = [this](int id) { return commandShortcut ? withShortcut({}, commandShortcut(id)) : juce::String(); };
    for (int i = 0; i < segments.size(); ++i) segments.segment(i).setTooltip("Browser: " + segments.segment(i).getButtonText() + hint(segmentCommands[i]));
    closeButton.setTooltip("Close browser" + hint(command::showBrowser));
}

void Browser::paint(juce::Graphics& g)
{
    g.setColour(palette::surface);
    g.fillRoundedRectangle(getLocalBounds().toFloat(), 2.0f);
    g.setColour(palette::text);
    g.setFont(style::font(12.0f).boldened());
    g.drawText("Browser", 10, 0, getWidth() - 50, headerHeight, juce::Justification::centredLeft, false);
}

void Browser::resized()
{
    closeButton.setBounds(getWidth() - 30, (headerHeight - 24) / 2, 24, 24);
    segments.setBounds(8, headerHeight, getWidth() - 16, segmentHeight);
    const auto area = getLocalBounds().withTrimmedTop(headerHeight + segmentHeight + 8);
    for (auto* list : { static_cast<juce::Component*>(&trackList), static_cast<juce::Component*>(&rackList), static_cast<juce::Component*>(&plugins_), static_cast<juce::Component*>(&audio_) })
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
