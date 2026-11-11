#pragma once
#include "TempoLane.h"
// D42 — tempo track: map arithmetic, the session write path, the lane gestures and the commands.

namespace composer
{
struct TempoLaneChecks
{
    using Point = tempo::Point;
    static constexpr int label = 100, rulerBase = 24, ruler = rulerBase + locator::bandHeight; // D90: the locator band closes the ruler
    static constexpr double scale = 18;
    static juce::MouseEvent event(juce::Component& target, juce::Point<float> point, int mods = 0)
    {
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), point,
            juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | mods), 1.0f, 0, 0, 0, 0,
            &target, &target, juce::Time::getCurrentTime(), point, juce::Time::getCurrentTime(), 1, false);
    }
    static juce::Point<float> at(TempoLane& lane, double beat, double bpm) { return { lane.xOf(beat), lane.yOf(bpm) }; }
    static void stroke(TempoLane& lane, juce::Point<float> from, juce::Point<float> to, int mods = 0)
    {
        lane.mouseDown(event(lane, from, mods));
        for (int i = 1; i <= 8; ++i) lane.mouseDrag(event(lane, from + (to - from) * (i / 8.0f), mods));
        lane.mouseUp(event(lane, to, mods));
    }
    static bool near(double a, double b, double tolerance = 0.6) { return std::abs(a - b) <= tolerance; }

    static void arithmetic()
    {
        const std::vector<Point> map { { 0, 120, 0.0f }, { 8, 140 } };
        require(tempo::insert(map, 4, 130) == std::vector<Point> { { 0, 120, 0.0f }, { 4, 130, 0.0f }, { 8, 140 } },
                "An inserted point keeps the ramp it splits");
        require(tempo::insert(map, 8, 150).back().bpm == 150 && tempo::insert(map, 8, 150).size() == 2,
                "Inserting on an existing beat replaces it");
        require(tempo::insert(map, 4, 500)[1].bpm == 300 && tempo::insert(map, 4, 64.456)[1].bpm == 64.46,
                "BPM is clamped to 300 and rounded to 0.01");
        require(tempo::remove(map, { 0, 8 }) == std::vector<Point> { { 0, 120, 0.0f } }, "The first point is never removed");
        require(tempo::toggleRamp(map, { 0, 8 })[0].curve == 0 && tempo::toggleRamp(map, { 0, 8 })[1].curve == 0
                    && tempo::toggleRamp(map, { 0 })[0].curve == 1,
                "Ramp toggles: any step makes all ramps, all ramps become steps");
        const std::vector<Point> three { { 0, 120 }, { 4, 100 }, { 8, 90 } };
        const auto moved = tempo::move(three, { 0, 4 }, 4, 10, 1.0 / 16);
        require(moved.map == std::vector<Point> { { 0, 130 }, { 8, 110 } } && moved.selection == std::vector<double> { 0, 8 },
                "The first point keeps beat 0; a moved point replaces the one it lands on");
        require(tempo::move(three, { 4 }, -10, 0, 1.0 / 16).map[1].beat == 1.0 / 16, "Moved points stay after beat 0");
        require(tempo::replaceRange({ { 0, 120 }, { 2, 90 }, { 3, 95 }, { 9, 80 } }, { { 4, 130 }, { 1, 100 }, { 3, 110 } })
                    == std::vector<Point> { { 0, 120 }, { 1, 100, 0.0f }, { 3, 110, 0.0f }, { 4, 130, 1.0f }, { 9, 80 } },
                "A stroke replaces its range, ramps through its points and holds the last one");
        const auto range = tempo::scale(three);
        require(near(range.low, 85, 1.0e-9) && near(range.high, 125, 1.0e-9) && tempo::scale({ { 0, 22 } }).low == 20,
                "The scale pads the min/max by at least 5 BPM inside 20-300");
    }

    static void session(const juce::File& directory)
    {
        ProjectSession s(directory.getChildFile("TempoTrack"));
        require(s.addTrack().wasOk() && s.addPart(0, 8).wasOk(), "Fixture part at beat 8");
        const auto partBeat = s.parts().front().start;
        require(s.setTempoPoints({}, "x").failed() && s.setTempoPoints({ { 1, 120 } }, "x").failed()
                    && s.setTempoPoints({ { 0, 120 }, { 4, 10 } }, "x").failed()
                    && s.setTempoPoints({ { 0, 120 }, { 4, 100 }, { 4, 90 } }, "x").failed(),
                "Invalid tempo maps are refused");
        require(s.tempoPoints().size() == 1, "A refused map leaves the tempo alone");
        const std::vector<Point> map { { 0, 120, 0.0f }, { 4, 60 }, { 12, 180 } };
        require(s.setTempoPoints(map, "Draw tempo").wasOk() && s.tempoPoints() == map, "A valid map is written");
        require(near(s.parts().front().start, partBeat, 1.0e-6), "Parts keep their beats when the tempo changes");
        s.undo();
        require(s.tempoPoints().size() == 1, "One undo removes the whole map write");
        s.redo();
        require(s.tempoPoints() == map, "Redo restores it");

        s.setTempoTrackHeight(500);
        require(s.tempoTrackHeight() == 240, "The tempo row height is clamped to 240");
        s.setTempoTrackHeight(96);
        s.setTempoTrackCollapsed(true);
        const auto file = directory.getChildFile("TempoTrack.composer");
        require(s.save(file).wasOk(), "Save with tempo row state");
        require(s.newComposition().wasOk() && s.tempoTrackHeight() == 64 && !s.tempoTrackCollapsed(),
                "A new document has the default, expanded tempo row");
        require(s.open(file).wasOk() && s.tempoTrackHeight() == 96 && s.tempoTrackCollapsed() && s.tempoPoints() == map,
                "Height, collapsed state and tempo map survive save and reopen");
    }

    static void gestures(const juce::File& directory)
    {
        ProjectSession s(directory.getChildFile("TempoLane"));
        TempoLane lane(s, scale, rulerBase);
        lane.setSize(1200, ruler + s.tempoTrackHeight());
        lane.setView(label, 0);
        int changes = 0;
        juce::String error;
        lane.onChanged = [&changes] { ++changes; };
        lane.onError = [&error](juce::String text) { error = text; };

        // Select tool: a click on empty space adds a point on the grid; one undo removes it.
        lane.mouseDown(event(lane, at(lane, 8.04, 120)));
        lane.mouseUp(event(lane, at(lane, 8.04, 120)));
        require(s.tempoPoints().size() == 2 && s.tempoPoints()[1].beat == 8 && near(s.tempoPoints()[1].bpm, 120) && changes == 1,
                "A click adds a tempo point at the snapped beat");
        s.undo();
        require(s.tempoPoints().size() == 1, "One undo removes the added point");

        // Two selected points move together; the label reads the grabbed point's BPM while dragging.
        require(s.setTempoPoints({ { 0, 100 }, { 4, 120 }, { 8, 140 } }, "Fixture").wasOk(), "Move fixture");
        lane.refresh();
        lane.mouseDown(event(lane, at(lane, 4, 120)));
        lane.mouseUp(event(lane, at(lane, 4, 120)));
        const auto grab = at(lane, 8, 140);
        lane.mouseDown(event(lane, grab, juce::ModifierKeys::shiftModifier));
        lane.mouseDrag(event(lane, grab + juce::Point<float>(static_cast<float>(4 * scale), 0)));
        require(lane.label.isNotEmpty() && lane.preview.has_value(), "Dragging shows a live BPM label and a preview");
        lane.mouseUp(event(lane, grab + juce::Point<float>(static_cast<float>(4 * scale), 0)));
        const auto moved = s.tempoPoints();
        require(moved.size() == 3 && moved[1].beat == 8 && moved[2].beat == 12 && moved[1].bpm == 120 && moved[2].bpm == 140,
                "Both selected points move by the snapped beat delta");
        require(lane.selectedBeats().size() == 2, "The moved points stay selected");

        // Freehand over two bars: one ramped point per 1/16 grid step, replacing the points there.
        require(s.setTempoPoints({ { 0, 100 }, { 20, 90 }, { 40, 80 } }, "Fixture").wasOk(), "Freehand fixture");
        lane.refresh();
        lane.setTool(TempoLane::Tool::draw);
        stroke(lane, at(lane, 16, 100), at(lane, 24, 96));
        auto drawn = s.tempoPoints();
        const auto inStroke = std::count_if(drawn.begin(), drawn.end(), [](const Point& p) { return p.beat >= 16 && p.beat <= 24; });
        require(inStroke == 33 && drawn.back() == Point { 40, 80 }
                    && std::none_of(drawn.begin(), drawn.end(), [](const Point& p) { return p.beat == 20 && p.bpm == 90; }),
                "Freehand writes one point per grid step and replaces the points under the stroke");
        require(std::all_of(drawn.begin(), drawn.end(), [](const Point& p) { return p.beat < 16 || p.beat >= 24 || p.curve == 0; })
                    && std::find_if(drawn.begin(), drawn.end(), [](const Point& p) { return p.beat == 24; })->curve == 1,
                "Freehand points ramp and the last one holds");
        s.undo();
        require(s.tempoPoints().size() == 3, "A freehand stroke is one undo step");

        // Shift-drag with the pencil: a straight line, two points.
        stroke(lane, at(lane, 16, 100), at(lane, 24, 90), juce::ModifierKeys::shiftModifier);
        drawn = s.tempoPoints();
        require(drawn.size() == 4 && drawn[1].beat == 16 && drawn[1].curve == 0 && drawn[2].beat == 24 && near(drawn[2].bpm, 90),
                "Shift-drag draws a straight ramp between two points");

        // Erase removes the points the stroke crosses, never the first.
        lane.setTool(TempoLane::Tool::erase);
        stroke(lane, at(lane, 0, 100), at(lane, 16, 100));
        require(s.tempoPoints().size() == 3 && s.tempoPoints()[0].beat == 0 && s.tempoPoints()[1].beat == 24,
                "Erase removes crossed points and keeps the first");

        // Commands on the selection.
        lane.setTool(TempoLane::Tool::select);
        lane.refresh();
        lane.mouseDown(event(lane, at(lane, 24, s.tempoPoints()[1].bpm)));
        lane.mouseUp(event(lane, at(lane, 24, s.tempoPoints()[1].bpm)));
        lane.toggleRamp();
        require(s.tempoPoints()[1].curve == 0, "Ramp to next turns the selected step into a ramp");
        lane.deleteSelection();
        require(s.tempoPoints().size() == 2, "Delete removes the selected tempo point");
        lane.mouseDown(event(lane, at(lane, 0, 100)));
        lane.mouseUp(event(lane, at(lane, 0, 100)));
        lane.deleteSelection();
        require(s.tempoPoints().size() == 2 && error.isNotEmpty(), "The first tempo point cannot be deleted");

        // Double-click opens the BPM field; Enter commits.
        lane.mouseDoubleClick(event(lane, at(lane, 0, 100)));
        require(lane.editing(), "Double-click opens the inline BPM field");
        lane.editor.setText("72.5", false);
        lane.finishEdit(true);
        require(!lane.editing() && s.tempoPoints()[0].bpm == 72.5, "Enter writes the typed BPM");

        // The lower edge resizes the row from the header column too.
        const auto edgeY = static_cast<float>(lane.getHeight() - 2);
        lane.mouseDown(event(lane, { 50, edgeY }));
        lane.mouseDrag(event(lane, { 50, edgeY + 30 }));
        lane.mouseUp(event(lane, { 50, edgeY + 30 }));
        require(s.tempoTrackHeight() == 94, "Dragging the header's lower edge grows the tempo row");
        s.setTempoTrackHeight(64);
        // The header chevron collapses the row; the collapsed strip takes no point gestures.
        lane.mouseDown(event(lane, { 10, ruler + 8.0f }));
        require(s.tempoTrackCollapsed() && lane.laneHeight() == TempoLane::collapsedHeight, "The chevron collapses the row");
        lane.toggleCollapsed();
        require(!lane.hitTest(500, ruler - 2) && lane.hitTest(500, ruler + 2), "Ruler clicks fall through to the timeline");
    }

};
}

static void checkTempoTrack(const juce::File& directory)
{
    composer::TempoLaneChecks::arithmetic();
    composer::TempoLaneChecks::session(directory);
    composer::TempoLaneChecks::gestures(directory);
}
