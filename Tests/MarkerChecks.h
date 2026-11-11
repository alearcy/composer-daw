#pragma once
#include "MarkerLanes.h"
#include "MarkerList.h"
// D45 — marker tracks: arithmetic, the session model, lane gestures, the list and the commands.

namespace composer
{
struct MarkerChecks
{
    static constexpr int label = 100;
    static constexpr double scale = 18;
    static juce::MouseEvent event(juce::Component& target, juce::Point<float> point, int mods = 0)
    {
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), point,
            juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | mods), 1.0f, 0, 0, 0, 0,
            &target, &target, juce::Time::getCurrentTime(), point, juce::Time::getCurrentTime(), 1, false);
    }
    static void drag(MarkerLanes& lanes, juce::Point<float> from, juce::Point<float> to, int mods = 0)
    {
        lanes.mouseDown(event(lanes, from, mods));
        for (int i = 1; i <= 6; ++i) lanes.mouseDrag(event(lanes, from + (to - from) * (i / 6.0f), mods));
        lanes.mouseUp(event(lanes, to, mods));
    }
    static bool near(double a, double b) { return std::abs(a - b) <= 1.0e-4; }

    static void arithmetic()
    {
        using marker::Marker;
        const std::vector<Marker> list { { 3, "Hit", "L1", {}, 8, 8 }, { 1, "Scene A", "L2", {}, 0, 16, true }, { 2, "Dialogue", "L1", {}, 8, 8 } };
        require(marker::firstFreeId(list) == 4 && marker::firstFreeId({ list[0] }) == 1, "The first free id fills gaps from 1");
        const auto order = marker::sorted(list);
        require(order[0].id == 1 && order[1].id == 2 && order[2].id == 3, "Markers sort by start, then id, across lanes");
        require(marker::next(list, 0)->id == 2 && !marker::next(list, 8) && marker::previous(list, 8)->id == 1
                    && !marker::previous(list, 0),
                "Next and previous skip the marker at the playhead; a range counts by its start");
        require(marker::find(list, "3")->id == 3 && marker::find(list, "dial")->id == 2 && !marker::find(list, "7")
                    && !marker::find(list, " "),
                "Go to marker finds an id or part of a name, ignoring case");
    }

    static void session(const juce::File& directory)
    {
        ProjectSession s(directory.getChildFile("Markers"));
        require(s.markerLanes().empty() && s.markers().empty(), "A new document has no marker tracks");
        int point = 0, range = 0;
        require(s.addMarker({}, 4, 4, false, &point).wasOk(), "Adding a marker without a lane");
        require(s.markerLanes().size() == 1 && s.markers().size() == 1 && s.markers()[0].lane == s.markerLanes()[0].id
                    && point == 1 && s.markers()[0].name == "Marker 1" && !s.markers()[0].range,
                "creates the first lane and a point marker with id 1");
        s.undo();
        require(s.markerLanes().empty() && s.markers().empty(), "One undo removes the marker and the lane it created");
        s.redo();
        const auto lane = s.markerLanes()[0].id;
        require(s.addMarker(lane, 8, 16, true, &range).wasOk() && range == 2 && s.markerById(2)->range
                    && near(s.markerById(2)->end, 16),
                "A range marker keeps its start and end");
        require(s.addMarker(lane, 8, 8, true).failed() && s.addMarker("nope", 1, 1, false).failed() && s.addMarker(lane, -1, -1, false).failed(),
                "Empty ranges, unknown lanes and negative positions are refused");

        auto edited = *s.markerById(1);
        edited.id = 2;
        require(s.updateMarker(1, edited, "x").failed(), "A duplicate id is refused");
        edited.id = 7;
        edited.name = "Hit";
        edited.colour = juce::Colour(0xff4a6ba8);
        require(s.updateMarker(1, edited, "Edit marker").wasOk() && s.markerById(7) && !s.markerById(1)
                    && s.markerById(7)->name == "Hit" && s.markerById(7)->colour == juce::Colour(0xff4a6ba8),
                "Id, name and colour are edited in one step");
        require(s.addMarker(lane, 2, 2, false, &point).wasOk() && point == 1, "A freed id is reused by the next marker");

        // Anchor: a locked marker keeps its time, a musical one its beat, when the tempo changes.
        auto locked = *s.markerById(7);
        locked.locked = true;
        require(s.updateMarker(7, locked, "Lock").wasOk() && s.markerById(7)->locked, "Lock to timecode");
        const auto lockedSeconds = s.secondsAtBeat(s.markerById(7)->start);
        require(s.setTempoPoints({ { 0, 60 } }, "Halve tempo").wasOk(), "Tempo change");
        require(near(s.secondsAtBeat(s.markerById(7)->start), lockedSeconds) && near(s.markerById(7)->start, 2),
                "A locked marker keeps its time when the tempo changes");
        require(near(s.markerById(2)->start, 8) && near(s.markerById(2)->end, 16), "A musical marker keeps its beats");
        s.undo();

        // Lanes: add, rename, move, view state, delete with their markers.
        juce::String second;
        require(s.addMarkerLane("Scenes", &second).wasOk() && s.markerLanes().size() == 2, "Add marker track");
        require(s.renameMarkerLane(second, "Cues").wasOk() && s.markerLanes()[1].name == "Cues"
                    && s.renameMarkerLane(second, " ").failed(),
                "Rename marker track; an empty name is refused");
        require(s.moveMarkerLane(second, -1).wasOk() && s.markerLanes()[0].id == second, "Move marker track up");
        int cue = 0;
        require(s.addMarker(second, 20, 20, false, &cue).wasOk(), "Marker on the second lane");
        s.setMarkerLaneHeight(second, 500);
        s.setMarkerLaneCollapsed(lane, true);
        require(s.markerLaneHeight(second) == marker::maximumHeight && s.markerLaneCollapsed(lane), "Lane height is clamped");
        require(s.setLoopToMarkerRange(cue).failed() && s.setLoopToMarkerRange(2).wasOk() && s.isLooping()
                    && near(s.loopRangeInBeats().startBeats, 8) && near(s.loopRangeInBeats().endBeats, 16),
                "Set loop to range loops a range marker only");

        const auto file = directory.getChildFile("Markers.composer");
        const auto before = s.markers();
        require(s.save(file).wasOk() && s.newComposition().wasOk() && s.markers().empty(), "Save, then a new document");
        require(s.open(file).wasOk(), "Reopen");
        const auto after = s.markers();
        bool same = after.size() == before.size();
        for (size_t i = 0; same && i < after.size(); ++i)
            same = after[i].id == before[i].id && after[i].name == before[i].name && after[i].lane == before[i].lane
                && after[i].colour == before[i].colour && after[i].range == before[i].range && after[i].locked == before[i].locked
                && near(after[i].start, before[i].start) && near(after[i].end, before[i].end);
        require(same && s.markerLanes().size() == 2 && s.markerLanes()[0].name == "Cues", "Markers and lanes survive save and reopen");
        require(s.markerLaneHeight(second) == marker::maximumHeight && s.markerLaneCollapsed(lane) && !s.markerLaneCollapsed(second),
                "Lane heights and collapsed state survive save and reopen");

        // MIDI interchange: names and beats round-trip; ranges come back as points.
        const auto midi = directory.getChildFile("Markers.mid");
        std::vector<juce::ValueTree> added;
        require(s.addNotes({ { 0, 1, 60, 90 } }, added).wasOk(), "A note so the file has a part");
        require(s.exportMidi(midi).wasOk() && s.importMidi(midi).wasOk(), "Export and import a MIDI file with markers");
        const auto imported = s.markers();
        require(s.markerLanes().size() == 1 && s.markerLanes()[0].name == "Markers" && imported.size() == before.size() + 1,
                "Imported markers land on one new lane named after the file; a range adds a cue at its end");
        const auto has = [&imported](const juce::String& name, double beat)
        { return std::any_of(imported.begin(), imported.end(), [&](const marker::Marker& m) { return m.name == name && near(m.start, beat) && !m.range; }); };
        require(has("Hit", 4) && has("Marker 1", 2) && has("Marker 2", 8) && has("Marker 2", 16) && has("Marker " + juce::String(cue), 20),
                "Marker names and beats survive MIDI export and import");

        require(s.removeMarkerLane(s.markerLanes()[0].id).wasOk() && s.markers().empty() && s.markerLanes().empty(),
                "Deleting a marker track removes its markers");
        s.undo();
        require(s.markers().size() == imported.size(), "One undo restores the lane and its markers");
    }

    static void gestures(const juce::File& directory)
    {
        ProjectSession s(directory.getChildFile("MarkerLanes"));
        require(s.addMarkerLane("Hits").wasOk(), "Lane fixture");
        MarkerLanes lanes(s, scale);
        lanes.setSize(1200, lanes.totalHeight());
        lanes.setView(label, 0);
        int changes = 0;
        lanes.onChanged = [&changes] { ++changes; };
        const auto at = [&lanes](double beat) { return juce::Point<float>(lanes.xOf(beat), 28.0f); };
        require(lanes.totalHeight() == marker::defaultHeight, "One lane at the default height");

        lanes.mouseDown(event(lanes, at(4.02)));
        lanes.mouseUp(event(lanes, at(4.02)));
        require(s.markers().size() == 1 && near(s.markers()[0].start, 4) && !s.markers()[0].range && changes == 1
                    && lanes.selectedMarkers() == std::vector<int> { 1 },
                "A click on empty lane space adds a snapped point marker and selects it");
        s.undo();
        lanes.refresh();
        require(s.markers().empty() && lanes.selectedMarkers().empty(), "One undo removes it");

        drag(lanes, at(8), at(16));
        require(s.markers().size() == 1 && s.markers()[0].range && near(s.markers()[0].start, 8) && near(s.markers()[0].end, 16),
                "A drag on empty lane space adds a range marker");
        const int id = s.markers()[0].id;

        int previews = 0;
        lanes.onPreview = [&previews] { ++previews; };
        lanes.mouseDown(event(lanes, at(10)));
        lanes.mouseDrag(event(lanes, at(14)));
        require(previews > 0 && near(lanes.shown()[0].start, 12) && near(s.markerById(id)->start, 8),
                "While dragging, the drawn markers (and the arrangement's lines) follow the preview before the commit");
        lanes.mouseUp(event(lanes, at(14)));
        s.undo();
        lanes.refresh();
        drag(lanes, at(10), at(14));
        require(near(s.markerById(id)->start, 12) && near(s.markerById(id)->end, 20), "Dragging a range moves it on the grid");
        s.undo();
        require(near(s.markerById(id)->start, 8), "A move is one undo step");
        lanes.refresh();

        drag(lanes, at(16), at(24));
        require(near(s.markerById(id)->start, 8) && near(s.markerById(id)->end, 24), "Dragging the end edge resizes the range");

        lanes.mouseDoubleClick(event(lanes, at(8.5)));
        require(lanes.editing(), "Double-click opens the inline name field");
        lanes.editor.setText("Main title", false);
        lanes.finishEdit(true);
        require(s.markerById(id)->name == "Main title", "Enter writes the typed name");

        lanes.toggleLockSelected();
        require(s.markerById(id)->locked, "Lock to timecode acts on the selection");

        // Tab commits and renames the next marker of the same lane, wrapping round to the first.
        int second = 0;
        require(s.addMarker(s.markerLanes()[0].id, 30, 30, false, &second).wasOk(), "Second marker on the lane");
        lanes.refresh();
        lanes.mouseDoubleClick(event(lanes, at(8.5)));
        lanes.editor.setText("Intro", false);
        lanes.editor.keyPressed(juce::KeyPress(juce::KeyPress::tabKey));
        require(s.markerById(id)->name == "Intro" && lanes.editing() && lanes.editedMarker == second,
                "Tab writes the name and opens the next marker on the lane");
        lanes.editor.keyPressed(juce::KeyPress(juce::KeyPress::tabKey));
        require(lanes.editing() && lanes.editedMarker == id, "At the last marker, Tab starts again from the first");
        lanes.finishEdit(false);
        require(s.removeMarkers({ second }).wasOk(), "Remove the second marker");
        lanes.refresh();

        lanes.setTool(MarkerLanes::Tool::erase);
        drag(lanes, at(2), at(30));
        require(s.markers().empty(), "Erase removes the markers it crosses");

        require(s.addMarker(s.markerLanes()[0].id, 4, 4, false).wasOk(), "Point marker for the collapsed check");
        lanes.mouseDown(event(lanes, { 12, 8 }));
        require(s.markerLaneCollapsed(s.markerLanes()[0].id) && lanes.totalHeight() == marker::collapsedHeight,
                "The chevron collapses a lane");
        require(lanes.boundsOf(s.markers()[0], lanes.rows()[0]).getWidth() > 20, "A collapsed lane keeps the point marker's label");
        s.removeMarkers({ s.markers()[0].id });
        lanes.mouseDown(event(lanes, { 12, 8 }));

        // Colour: a lane takes the picker's colour; markers without their own inherit it.
        const auto first = s.markerLanes()[0].id;
        juce::Colour picked { 0xff123456 };
        juce::String asked;
        lanes.onChooseColour = [&](const juce::String& what, juce::Colour, std::function<void(juce::Colour)> apply) { asked = what; apply(picked); };
        lanes.setTool(MarkerLanes::Tool::select);
        lanes.mouseDown(event(lanes, at(4)));
        lanes.mouseUp(event(lanes, at(4)));
        const int inherited = lanes.selectedMarkers().front();
        lanes.chooseLaneColour();
        require(asked == "Marker Track" && s.markerLanes()[0].colour == picked
                    && MarkerLanes::colourOf(s, *s.markerById(inherited)) == picked,
                "The marker track colour comes from the picker and its markers inherit it");
        picked = juce::Colour(0xff654321);
        lanes.chooseMarkerColour();
        require(s.markerById(inherited)->colour == picked && s.markerLanes()[0].colour != picked,
                "A marker can take a picker colour of its own");
        lanes.resetMarkerColour();
        lanes.resetLaneColour();
        require(s.markerById(inherited)->colour.isTransparent() && s.markerLanes()[0].colour.isTransparent()
                    && MarkerLanes::colourOf(s, *s.markerById(inherited)) == MarkerLanes::laneColour(0),
                "Reset returns the marker to its track colour and the track to its default hue");

        // Resize from the header's lower edge, then drag the first lane below the second.
        lanes.mouseDown(event(lanes, { 50, marker::defaultHeight - 2.0f }));
        lanes.mouseDrag(event(lanes, { 50, marker::defaultHeight + 18.0f }));
        lanes.mouseUp(event(lanes, { 50, marker::defaultHeight + 18.0f }));
        require(s.markerLaneHeight(first) == marker::defaultHeight + 20, "The lower edge resizes a lane from its header");
        require(s.addMarkerLane("Scenes").wasOk(), "Second lane");
        lanes.setSize(1200, lanes.totalHeight());
        lanes.mouseDown(event(lanes, { 50, 10 }));
        lanes.mouseDrag(event(lanes, { 50, 40 }));
        lanes.mouseUp(event(lanes, { 50, static_cast<float>(lanes.totalHeight() - 6) }));
        require(s.markerLanes()[1].id == first && s.markerLanes()[0].name == "Scenes", "Dragging a header moves the lane down");
        s.undo();
        require(s.markerLanes()[0].id == first, "The move is one undo step");
    }

    static void commandsAndList(const juce::File& directory)
    {
        MainComponent main(directory.getChildFile("MarkerCommands"));
        auto& s = main.session;
        const auto ids = main.commands.search("marker");
        for (const auto id : { command::addMarkerAtPlayhead, command::previousMarker, command::nextMarker, command::goToMarker,
                               command::goToMarker1, command::goToMarker9, command::addMarkerTrack, command::showMarkerList,
                               command::renameMarker, command::toggleMarkerLock, command::setLoopToMarkerRange })
            require(std::find(ids.begin(), ids.end(), id) != ids.end(), "Every marker action is discoverable in Commands search");
        bool inRulerMenu = false;
        const auto rulerMenu = main.rulerRowsMenu();
        for (juce::PopupMenu::MenuItemIterator it(rulerMenu); it.next();) inRulerMenu |= it.getItem().itemID == command::addMarkerTrack;
        require(inRulerMenu, "The ruler menu offers Add marker track");
        require(!main.commands.enabled(command::renameMarker) && !main.commands.enabled(command::toggleMarkerLock),
                "Marker edits need a selected marker");

        require(s.seek(4).wasOk(), "Playhead at beat 4");
        main.commands.invoke(command::addMarkerAtPlayhead);
        require(s.seek(12).wasOk(), "Playhead at beat 12");
        main.commands.invoke(command::addMarkerAtPlayhead);
        require(s.markers().size() == 2 && near(s.markers()[0].start, 4) && near(s.markers()[1].start, 12),
                "Add marker at playhead drops a point marker where the playhead is");
        require(main.commands.enabled(command::renameMarker), "The new marker is selected");
        main.commands.invoke(command::previousMarker);
        require(near(s.positionInBeats(), 4), "Previous marker locates to it");
        main.commands.invoke(command::nextMarker);
        require(near(s.positionInBeats(), 12), "Next marker locates to it");
        main.commands.invoke(command::goToMarker1);
        require(near(s.positionInBeats(), 4), "Go to marker 1 locates by id");

        require(main.roll.rulerHeight() == main.roll.markerRowTop() + PianoRoll::markerRowHeight + locator::bandHeight,
                "The piano-roll ruler gains a marker row under the timeline rows");
        MarkerList list(s);
        list.setSize(820, 300);
        std::optional<double> playedFrom;
        list.onPlayFrom = [&playedFrom](std::optional<double> beat) { playedFrom = beat; };
        list.table.selectRow(1);
        require(list.keyPressed(juce::KeyPress(juce::KeyPress::spaceKey)) && playedFrom && near(*playedFrom, 12),
                "Space in the list plays from the selected marker");
        require(list.shown().size() == 2 && list.cellText(0, MarkerList::kind) == "Point", "The list shows every marker");
        list.editCell(0, MarkerList::name, "Downbeat");
        list.editCell(0, MarkerList::id, "5");
        require(s.markerById(5) && s.markerById(5)->name == "Downbeat", "Name and id edit inline");
        list.editCell(0, MarkerList::id, "2");
        require(!s.markerById(2) || s.markerById(2)->name != "Downbeat", "A duplicate id typed in the list is refused");
        list.editCell(0, MarkerList::start, "3.1.000");
        require(near(s.markerById(5)->start, 8), "Start edits in the transport format (bar 3 beat 1 is beat 8)");
        list.chooseCell(0, MarkerList::kind, 2);
        list.chooseCell(0, MarkerList::anchor, 2);
        require(s.markerById(5)->range && near(s.markerById(5)->end, 12) && s.markerById(5)->locked,
                "Kind and anchor change from their cell menus");
    }
};
}

static void checkMarkers(const juce::File& directory)
{
    composer::MarkerChecks::arithmetic();
    composer::MarkerChecks::session(directory);
    composer::MarkerChecks::gestures(directory);
    composer::MarkerChecks::commandsAndList(directory);
}
