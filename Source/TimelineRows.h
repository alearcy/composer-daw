#pragma once
#include "ComposerTheme.h"
#include "ProjectSession.h"

namespace composer::timelineRows
{
// D44: the stacked ruler rows. Each surface paints its own Bars row; Timecode, Time and Samples are
// painted here so both rulers label the same instants. `xOf` maps a project beat to a local x.
struct Row
{
    timecode::Format format;
    int top = 0, height = 0;
};
inline std::vector<Row> layout(int rows, int baseHeight)
{
    std::vector<Row> result;
    int y = 0;
    for (auto format : timecode::rowsOf(rows))
    {
        const int h = result.empty() ? baseHeight : timecode::extraRowHeight;
        result.push_back({ format, y, h });
        y += h;
    }
    return result;
}
inline juce::String caption(const ProjectSession& session, timecode::Format format)
{
    if (format == timecode::Format::timecode) return juce::String("TC ") + timecode::name(session.timecodeRate());
    if (format == timecode::Format::samples) return "Samples " + juce::String(session.displaySampleRate() / 1000.0, 1) + "k";
    return timecode::name(format);
}

inline void paintRow(juce::Graphics& g, const ProjectSession& session, timecode::Format format, juce::Rectangle<int> area,
                     double fromBeat, double toBeat, const std::function<float(double)>& xOf)
{
    if (format == timecode::Format::bars || !(toBeat > fromBeat)) return;
    constexpr double minPixels = 92;
    const auto s0 = session.secondsAtBeat(fromBeat), s1 = session.secondsAtBeat(toBeat);
    if (!(s1 > s0)) return;
    const auto pixelsPerSecond = (xOf(toBeat) - xOf(fromBeat)) / (s1 - s0);
    g.setFont(11.0f);
    float lastX = -1.0e9f;
    const auto mark = [&](double seconds, const juce::String& label)
    {
        const auto x = xOf(session.beatAtSeconds(seconds));
        // A tempo ramp can bunch labels together: skip one that would overlap the previous.
        if (x - lastX < static_cast<float>(minPixels) * 0.8f) return;
        lastX = x;
        g.setColour(palette::grid);
        g.drawVerticalLine(juce::roundToInt(x), static_cast<float>(area.getY()), static_cast<float>(area.getBottom()));
        g.setColour(palette::secondary);
        g.drawText(label, juce::roundToInt(x) + 3, area.getY(), static_cast<int>(minPixels), area.getHeight(), juce::Justification::centredLeft);
    };
    if (format == timecode::Format::timecode)
    {
        const auto rate = session.timecodeRate();
        const auto start = session.timecodeStartFrame();
        const auto step = timecode::timecodeStep(pixelsPerSecond, rate, minPixels);
        for (auto frame = timecode::nextRoundFrame(timecode::frameAt(s0, rate, start), step, rate);
             timecode::secondsAt(frame, rate, start) <= s1; frame = timecode::nextRoundFrame(frame + 1, step, rate))
            mark(timecode::secondsAt(frame, rate, start), timecode::text(timecode::fieldsOf(frame, rate), rate));
        // D105: once a frame is wide, subframes (80 per frame) label the row between frames as "…:ff.sf".
        if (const auto framePixels = pixelsPerSecond / timecode::realFps(rate); step == 1 && framePixels >= 2 * minPixels)
        {
            std::int64_t sub = 40;
            for (const std::int64_t candidate : { 1, 2, 5, 10, 20, 40 })
                if (static_cast<double>(candidate) / 80.0 * framePixels >= minPixels) { sub = candidate; break; }
            for (auto frame = timecode::frameAt(s0, rate, start); timecode::secondsAt(frame, rate, start) <= s1; ++frame)
                for (auto k = sub; k < 80; k += sub)
                    mark(timecode::secondsAt(frame, rate, start) + static_cast<double>(k) / 80.0 / timecode::realFps(rate),
                         juce::String(timecode::text(timecode::fieldsOf(frame, rate), rate)) + "." + juce::String(k).paddedLeft('0', 2));
        }
    }
    else if (format == timecode::Format::time)
    {
        const auto step = timecode::clockStep(pixelsPerSecond, minPixels);
        // Index the labels (never accumulate the step), so tenths of a millisecond stay exact three hours in.
        for (auto i = static_cast<std::int64_t>(std::ceil(s0 / step - 1.0e-9)); static_cast<double>(i) * step <= s1; ++i)
            mark(static_cast<double>(i) * step, timecode::clock(static_cast<double>(i) * step, step < 0.001 ? 4 : 3));
    }
    else
    {
        const auto rate = session.displaySampleRate();
        const auto step = timecode::sampleStep(pixelsPerSecond / rate, minPixels);
        const auto first = timecode::sampleAt(s0, rate);
        for (auto sample = (first + step - 1) / step * step; static_cast<double>(sample) / rate <= s1; sample += step)
            mark(static_cast<double>(sample) / rate, juce::String(sample));
    }
}

// Every row except Bars, which each surface paints itself, inside `lane` (its top is the ruler's top).
inline void paintExtraRows(juce::Graphics& g, const ProjectSession& session, int baseHeight, juce::Rectangle<int> lane,
                           double fromBeat, double toBeat, const std::function<float(double)>& xOf)
{
    for (const auto& row : layout(session.rulerRows(), baseHeight))
    {
        if (row.format == timecode::Format::bars) continue;
        const juce::Rectangle<int> area { lane.getX(), lane.getY() + row.top, lane.getWidth(), row.height };
        const juce::Graphics::ScopedSaveState saved(g);
        g.reduceClipRegion(area);
        paintRow(g, session, row.format, area, fromBeat, toBeat, xOf);
    }
}
// The row names in the column left of the ruler; Bars is named by its surface (meter or track header).
inline void paintCaptions(juce::Graphics& g, const ProjectSession& session, int baseHeight, juce::Rectangle<int> column)
{
    g.setColour(palette::secondary);
    g.setFont(11.0f);
    for (const auto& row : layout(session.rulerRows(), baseHeight))
        if (row.format != timecode::Format::bars)
            g.drawText(caption(session, row.format), column.getX() + 8, column.getY() + row.top, std::max(0, column.getWidth() - 14),
                       row.height, juce::Justification::centredRight);
}
}
