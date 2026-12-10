#pragma once
// D117: the body of the Export MusicXML dialog: the tracks to write, their slur switches and the range. The owner
// puts it in the kit dialog and reads the choices when the dialog is answered. Message thread only.
#include "ProjectSession.h"
#include <ComposerStyle.h>

namespace composer
{
class MusicXmlExportView final : public juce::Component
{
public:
    static constexpr int rowHeight = 28, headerHeight = 18, rangeHeight = 50, visibleRows = 8;

    // `loopBars` is {0, 0} without a loop range.
    MusicXmlExportView(std::vector<ProjectSession::ScoreExportTrack> source, const std::vector<juce::ValueTree>& selected,
                       std::pair<int, int> projectBars, std::pair<int, int> loopBars)
        : tracks(std::move(source))
    {
        const auto isSelected = [&](const juce::ValueTree& track) { return std::find(selected.begin(), selected.end(), track) != selected.end(); };
        const bool anySelected = std::any_of(tracks.begin(), tracks.end(), [&](const auto& t) { return isSelected(t.track); });
        for (const auto& track : tracks)
        {
            auto row = std::make_unique<Row>(track);
            row->include.setToggleState(anySelected ? isSelected(track.track) : !track.muted, juce::dontSendNotification);
            row->slurs.setToggleState(track.slurs, juce::dontSendNotification);
            row->update();
            rows.addAndMakeVisible(*row);
            list.push_back(std::move(row));
        }
        viewport.setViewedComponent(&rows, false);
        viewport.setScrollBarsShown(true, false);
        addAndMakeVisible(viewport);
        const auto describe = [](const juce::String& name, std::pair<int, int> bars)
        { return name + juce::String::fromUTF8(" \xe2\x80\x94 bars ") + juce::String(bars.first) + " to " + juce::String(bars.second); };
        range.setTitle("Range");
        range.addItem(describe("Whole project", projectBars), 1);
        if (loopBars.first > 0) range.addItem(describe("Loop range", loopBars), 2);
        range.setSelectedId(1, juce::dontSendNotification);
        addAndMakeVisible(range);
    }

    int preferredHeight() const { return headerHeight + std::min((int) list.size(), visibleRows) * rowHeight + 2 + rangeHeight; }
    bool loopRange() const { return range.getSelectedId() == 2; }
    std::vector<ProjectSession::ScoreExportChoice> choices() const
    {
        std::vector<ProjectSession::ScoreExportChoice> result;
        for (const auto& row : list)
            if (row->include.getToggleState())
                result.push_back({ row->track.track, row->track.slursAllowed && row->slurs.getToggleState() });
        return result;
    }

    void paint(juce::Graphics& g) override
    {
        g.setColour(style::colours::secondary);
        g.setFont(style::font(style::metrics::small));
        const auto columns = columnsFor(getWidth());
        g.drawText("TRACK", columns.name, 0, columns.staff - columns.name, headerHeight, juce::Justification::centredLeft);
        g.drawText("STAFF", columns.staff, 0, columns.slurs - columns.staff, headerHeight, juce::Justification::centredLeft);
        g.drawText("SLURS FROM LEGATO", columns.slurs - 8, 0, getWidth() - columns.slurs + 8, headerHeight, juce::Justification::centred);
        g.drawText("RANGE", 0, range.getY() - 18, getWidth(), 16, juce::Justification::centredLeft);
        g.setColour(style::colours::canvas);
        g.fillRect(viewport.getBounds().expanded(1));
        g.setColour(style::colours::divider);
        g.drawRect(viewport.getBounds().expanded(1));
    }

    void resized() override
    {
        range.setBounds(0, getHeight() - 22, getWidth(), 22);
        viewport.setBounds(juce::Rectangle<int>(0, headerHeight, getWidth(), getHeight() - headerHeight - rangeHeight).reduced(1));
        const auto contentHeight = (int) list.size() * rowHeight;
        rows.setSize(viewport.getWidth() - (contentHeight > viewport.getHeight() ? viewport.getScrollBarThickness() : 0), contentHeight);
        for (size_t i = 0; i < list.size(); ++i) list[i]->setBounds(0, (int) i * rowHeight, rows.getWidth(), rowHeight);
    }

private:
    struct Columns { int name, staff, slurs; };
    static Columns columnsFor(int width) { return { 32, width - 270, width - 110 }; }

    struct Row final : juce::Component
    {
        explicit Row(const ProjectSession::ScoreExportTrack& t) : track(t)
        {
            include.setTitle("Export " + t.name);
            slurs.setTitle("Slurs from legato, " + t.name);
            if (!t.slursAllowed) slurs.setTooltip("A grand staff is not slurred from legato playing");
            for (auto* box : { &include, &slurs })
            {
                box->setWantsKeyboardFocus(false);
                addAndMakeVisible(box);
            }
            include.onClick = [this] { update(); };
        }
        void update()
        {
            slurs.setEnabled(include.getToggleState() && track.slursAllowed);
            repaint();
        }
        void resized() override
        {
            include.setBounds(6, 4, 24, getHeight() - 8);
            slurs.setBounds(columnsFor(getWidth()).slurs + 38, 4, 24, getHeight() - 8);
        }
        void paint(juce::Graphics& g) override
        {
            const auto columns = columnsFor(getWidth());
            g.setColour(style::colours::divider);
            g.fillRect(0, getHeight() - 1, getWidth(), 1);
            g.setColour(include.getToggleState() ? style::colours::text : style::colours::secondary);
            g.setFont(style::font());
            g.drawText(track.name, columns.name, 0, columns.staff - columns.name - 8, getHeight(), juce::Justification::centredLeft);
            g.setColour(style::colours::secondary);
            g.setFont(style::font(style::metrics::small));
            g.drawText(track.staff, columns.staff, 0, columns.slurs - columns.staff, getHeight(), juce::Justification::centredLeft);
        }
        ProjectSession::ScoreExportTrack track;
        juce::ToggleButton include, slurs;
    };

    std::vector<ProjectSession::ScoreExportTrack> tracks;
    juce::Component rows;
    std::vector<std::unique_ptr<Row>> list;
    juce::Viewport viewport;
    juce::ComboBox range;
};
}
