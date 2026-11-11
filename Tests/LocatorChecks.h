#pragma once
#include "Locators.h"
// D90 — locators: loop, punch and project ranges in the model, both rulers and the commands.

namespace composer
{
struct LocatorChecks
{
    using Range = locator::Range;
    static bool near(double a, double b) { return std::abs(a - b) <= 1.0e-6; }
    static bool same(const std::optional<Range>& range, double start, double end)
    {
        return range && near(range->start, start) && near(range->end, end);
    }
    static juce::MouseEvent event(juce::Component& target, juce::Point<float> point, int mods = 0)
    {
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), point,
            juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier | mods), 1.0f, 0, 0, 0, 0,
            &target, &target, juce::Time::getCurrentTime(), point, juce::Time::getCurrentTime(), 1, false);
    }
    static void drag(juce::Component& target, juce::Point<float> from, juce::Point<float> to, int mods = 0)
    {
        target.mouseDown(event(target, from, mods));
        for (int i = 1; i <= 6; ++i) target.mouseDrag(event(target, from + (to - from) * (i / 6.0f), mods));
        target.mouseUp(event(target, to, mods));
    }

    static void arithmetic()
    {
        const auto xOf = [](double beat) { return static_cast<float>(beat * 10.0); };
        const std::optional<Range> range = Range { 4, 8 };
        require(locator::gripAt(range, 40, xOf) == locator::Grip::start && locator::gripAt(range, 83, xOf) == locator::Grip::end
                    && locator::gripAt(range, 60, xOf) == locator::Grip::body && locator::gripAt(range, 20, xOf) == locator::Grip::none
                    && locator::gripAt(std::nullopt, 60, xOf) == locator::Grip::none,
                "A press grabs an edge within five pixels, the body between them, or nothing");
        const auto snap = [](double beat) { return std::round(beat); };
        require(locator::dragged(range, locator::Grip::body, 5, 7.4, snap) == Range { 6, 10 }
                    && locator::dragged(range, locator::Grip::start, 4, 2.2, snap) == Range { 2, 8 }
                    && locator::dragged(range, locator::Grip::end, 8, 11.6, snap) == Range { 4, 12 }
                    && locator::dragged(range, locator::Grip::none, 10.2, 6.7, snap) == Range { 7, 10 }
                    && locator::dragged(range, locator::Grip::body, 5, -10, snap) == Range { 0, 4 },
                "Drags move, resize or draw a range on the snap; a move never passes zero");
        require(!locator::dragged(range, locator::Grip::start, 4, 9, snap).valid() && !Range { 3, 3 }.valid(),
                "A drag past the other edge gives an empty range, which is invalid");
        require(locator::kindAtRow(0) == locator::Kind::loop && locator::kindAtRow(15) == locator::Kind::punch
                    && locator::kindAtRow(29) == locator::Kind::project,
                "The band's rows are Loop, Punch and Project");
    }

    static void session(const juce::File& directory)
    {
        ProjectSession s(directory.getChildFile("Locators"));
        require(!s.loopLocators() && !s.punchRange() && s.projectEndFollowsContent() && s.projectRange() == Range { 0, 16 }
                    && !s.punchEnabled(),
                "A new document has no loop or punch locators, punch off and its end on its first part");
        const auto part = s.parts()[0].identity;
        require(s.movePart(part, 0, 4).wasOk() && s.resizePart(part, 8).wasOk() && near(s.projectRange().end, 12),
                "The project end follows the last part");
        require(s.selectPart(s.parts()[0].identity) && s.setLooping(true).wasOk()
                    && near(s.loopRangeInBeats().startBeats, 4) && near(s.loopRangeInBeats().endBeats, 12),
                "Without locators the loop follows the selected part");
        s.save(directory.getChildFile("LocatorsClean.composer"));
        require(!s.isModified() && s.setLocators(locator::Kind::loop, Range { 16, 24 }).wasOk() && s.isModified()
                    && same(s.loopLocators(), 16, 24)
                    && near(s.loopRangeInBeats().startBeats, 16) && near(s.loopRangeInBeats().endBeats, 24),
                "Setting the loop locators dirties the document and moves the transport loop");
        require(s.addPart(0, 30, 4).wasOk() && s.selectPart(s.parts()[1].identity) && s.setLooping(true).wasOk()
                    && near(s.loopRangeInBeats().startBeats, 16) && near(s.loopRangeInBeats().endBeats, 24),
                "Selecting another part never moves manual loop locators");
        s.undo();
        require(s.parts().size() == 1, "Undo the second part");
        require(s.setLocators(locator::Kind::loop, Range { 8, 8 }).failed() && s.setLocators(locator::Kind::loop, Range { -1, 2 }).failed()
                    && s.setLocators(locator::Kind::punch, Range { 10, 6 }).failed() && same(s.loopLocators(), 16, 24) && !s.punchRange(),
                "Empty, negative and reversed ranges are refused and change nothing");
        require(s.undo() && !s.loopLocators() && near(s.loopRangeInBeats().endBeats, 12), "One undo removes the loop locators");
        require(s.redo() && same(s.loopLocators(), 16, 24) && near(s.loopRangeInBeats().endBeats, 24), "Redo restores them");
        require(s.setLocators(locator::Kind::loop, std::nullopt).wasOk() && !s.loopLocators() && near(s.loopRangeInBeats().endBeats, 12),
                "Clear loop returns to the automatic loop");
        require(s.undo() && same(s.loopLocators(), 16, 24), "Clearing is one undo step");
        require(s.setLocators(locator::Kind::punch, Range { 6, 10 }).wasOk() && same(s.punchRange(), 6, 10), "Punch in and out");

        require(s.setProjectEnd(32).wasOk() && !s.projectEndFollowsContent() && s.projectRange() == Range { 0, 32 }, "A fixed project end");
        require(s.setProjectStart(40).failed() && s.setProjectStart(2).wasOk() && s.setProjectEnd(1).failed()
                    && s.projectRange() == Range { 2, 32 },
                "The project start stays before its end");
        require(s.setProjectEnd(std::nullopt).wasOk() && s.projectEndFollowsContent() && s.projectRange() == Range { 2, 12 },
                "The project end follows the content again");
        require(s.undo() && s.projectRange() == Range { 2, 32 }, "Undo fixes the end again");

        require(s.setTempo(90).wasOk() && same(s.loopLocators(), 16, 24) && same(s.punchRange(), 6, 10)
                    && s.projectRange() == Range { 2, 32 },
                "A tempo change keeps every locator on its beat");
        s.setPunchEnabled(true);
        const auto file = directory.getChildFile("Locators.composer");
        require(s.save(file).wasOk() && s.newComposition().wasOk() && !s.loopLocators() && !s.punchEnabled(), "Save, then a new document");
        require(s.open(file).wasOk() && same(s.loopLocators(), 16, 24) && same(s.punchRange(), 6, 10)
                    && s.projectRange() == Range { 2, 32 } && !s.projectEndFollowsContent() && !s.punchEnabled() && !s.isModified(),
                "Locators reopen with the document; punch on/off is view state and reopens off");

        // The composer's punched take: its last note ends on the part end within a rounding error.
        const auto example = juce::File(__FILE__).getParentDirectory().getParentDirectory()
            .getChildFile("Examples").getChildFile("locators.composer");
        const auto opened = s.open(example);
        require(opened.wasOk() && same(s.punchRange(), 4, 12) && !s.projectEndFollowsContent() && s.notes(s.parts()[0].identity).size() == 13,
                ("The saved locators example opens with its punch, project end and take: " + opened.getErrorMessage()).toRawUTF8());
        require(s.open(file).wasOk(), "Back to the saved fixture");

        int range = 0;
        require(s.addMarker({}, 40, 48, true, &range).wasOk() && s.setLoopToMarkerRange(range).wasOk()
                    && same(s.loopLocators(), 40, 48) && s.isLooping(),
                "Set loop to marker range sets the loop locators");

        // Stop at the project end: playback only, never a loop.
        if (s.canPlay())
        {
            require(s.setLooping(false).wasOk() && s.seek(4).wasOk() && s.play().wasOk(), "Play inside the project");
            require(!s.stopAtProjectEnd(), "Nothing stops before the end");
            require(s.moveTransport(33).wasOk() && s.stopAtProjectEnd() && !s.isPlaying() && near(s.positionInBeats(), 32),
                    "Playback that crosses the end stops on it");
            require(s.setLooping(true).wasOk() && s.seek(4).wasOk() && s.play().wasOk() && s.moveTransport(33).wasOk()
                        && !s.stopAtProjectEnd() && s.isPlaying(),
                    "The loop wins over the project end");
            s.stop();
            require(s.setLooping(false).wasOk() && s.seek(36).wasOk() && s.play().wasOk() && s.moveTransport(40).wasOk()
                        && !s.stopAtProjectEnd(),
                    "Playback started after the end runs on");
            s.stop();
        }
        else std::cout << "D90 stop at project end NOT VERIFIED: no playback device\n";
    }

    static juce::Component* timelineOf(Arrangement& arrangement)
    {
        for (auto* child : arrangement.getChildren())
            if (auto* viewport = dynamic_cast<juce::Viewport*>(child)) return viewport->getViewedComponent();
        return nullptr;
    }

    static void arrangementBand(const juce::File& directory)
    {
        MainComponent main(directory.getChildFile("LocatorRuler"));
        main.setSize(1240, 864);
        auto& s = main.session;
        require(s.parts().size() == 1 && near(s.parts()[0].start, 0) && near(s.parts()[0].length, 16), "A new document's part 0..16");
        main.refresh();
        auto* timeline = timelineOf(main.arrangement);
        require(timeline != nullptr, "Arrangement timeline");
        const float column = static_cast<float>(main.arrangement.trackColumnWidth());
        const auto x = [column](double beat) { return column + static_cast<float>(beat * 18.0); };
        // Bars is the only timeline row: the band starts under its 24 pixels.
        const float loopY = 29, punchY = 39, projectY = 49;

        drag(*timeline, { x(4), loopY }, { x(8.1), loopY });
        require(same(s.loopLocators(), 4, 8), "Dragging empty Loop row space draws the loop on the grid");
        drag(*timeline, { x(6), loopY }, { x(10), loopY });
        require(same(s.loopLocators(), 8, 12), "Dragging its body moves it");
        drag(*timeline, { x(8), loopY }, { x(10), loopY });
        require(same(s.loopLocators(), 10, 12), "Dragging its start edge resizes it");
        drag(*timeline, { x(12), loopY }, { x(9), loopY });
        require(same(s.loopLocators(), 10, 12), "An end dragged before the start is refused");
        drag(*timeline, { x(10.6), loopY }, { x(11.3), loopY }, juce::ModifierKeys::altModifier);
        require(s.loopLocators() && std::abs(s.loopLocators()->start - 10.7) < 1.0e-3 && std::abs(s.loopLocators()->end - 12.7) < 1.0e-3,
                "Alt bypasses the grid");
        require(s.undo() && same(s.loopLocators(), 10, 12), "Each band gesture is one undo step");
        timeline->mouseDown(event(*timeline, { x(20), loopY }));
        timeline->mouseDrag(event(*timeline, { x(24), loopY }));
        timeline->keyPressed(juce::KeyPress(juce::KeyPress::escapeKey));
        timeline->mouseUp(event(*timeline, { x(24), loopY }));
        require(same(s.loopLocators(), 10, 12), "Escape cancels a band drag");
        const auto before = s.positionInBeats();
        timeline->mouseDown(event(*timeline, { x(30), loopY }));
        timeline->mouseUp(event(*timeline, { x(30), loopY }));
        require(same(s.loopLocators(), 10, 12) && near(s.positionInBeats(), before), "A click in the band neither draws nor locates");

        drag(*timeline, { x(2), punchY }, { x(3), punchY });
        require(same(s.punchRange(), 2, 3) && same(s.loopLocators(), 10, 12), "The Punch row has its own range");

        drag(*timeline, { x(16), projectY }, { x(20), projectY });
        require(s.projectRange() == Range { 0, 20 } && !s.projectEndFollowsContent(), "Dragging the project end fixes it");
        drag(*timeline, { x(0), projectY }, { x(1), projectY });
        require(s.projectRange() == Range { 1, 20 }, "Dragging the project start moves it");
        drag(*timeline, { x(8), projectY }, { x(9), projectY });
        require(s.projectRange() == Range { 1, 20 }, "The project row has only its two grips");

        timeline->mouseMove(event(*timeline, { x(10), loopY }));
        require(timeline->getMouseCursor() == juce::MouseCursor::LeftRightResizeCursor, "A locator edge shows the resize cursor");
        main.commands.invoke(command::start);
        require(near(s.positionInBeats(), 1), "Go to project start goes to the project start");
        require(s.seek(6).wasOk(), "Move away");
        main.stopButton.onClick();
        require(near(s.positionInBeats(), 1), "A Stop press while stopped returns to the project start");
    }

    static void pianoRollBand(const juce::File& directory)
    {
        ProjectSession s(directory.getChildFile("LocatorRoll"));
        const auto part = s.parts()[0].identity;
        require(s.movePart(part, 0, 8).wasOk() && s.selectPart(part), "Roll fixture part at beat 8");
        PianoRoll roll(s);
        roll.setSize(900, 520);
        roll.refresh();
        juce::Component* ruler = nullptr;
        juce::Viewport* viewport = nullptr;
        for (auto* child : roll.getChildren())
        {
            if (child->getTitle().startsWith("Bars and grid")) ruler = child;
            if (auto* v = dynamic_cast<juce::Viewport*>(child)) viewport = v;
        }
        require(ruler != nullptr && roll.rulerHeight() == roll.locatorTop() + locator::bandHeight, "The roll ruler closes with the band");
        // The canvas is the part's local time: project beat 10 is two beats into the part.
        require(viewport != nullptr, "Roll viewport");
        const auto x = [viewport](double beat)
        { return static_cast<float>((beat - 8) * 88.0 - viewport->getViewPositionX()); };
        const float loopY = static_cast<float>(roll.locatorTop() + 5);
        drag(*ruler, { x(10), loopY }, { x(12), loopY });
        require(same(s.loopLocators(), 10, 12), "The piano-roll band draws the loop in project beats");
        drag(*ruler, { x(10), loopY + locator::rowHeight }, { x(11), loopY + locator::rowHeight });
        require(same(s.punchRange(), 10, 11), "and the punch range");
        ruler->mouseDown(event(*ruler, { x(14), loopY }));
        ruler->mouseDrag(event(*ruler, { x(16), loopY }));
        roll.cancelGesture();
        ruler->mouseUp(event(*ruler, { x(16), loopY }));
        require(same(s.loopLocators(), 10, 12), "Escape (cancel gesture) drops a roll band drag");
    }

    static void commands(const juce::File& directory)
    {
        MainComponent main(directory.getChildFile("LocatorCommands"));
        main.setSize(1240, 864);
        auto& s = main.session;
        const auto part = s.parts()[0].identity;
        require(s.movePart(part, 0, 4).wasOk() && s.resizePart(part, 8).wasOk() && s.selectPart(part), "Command fixture part 4..12");
        main.refresh();
        const auto ids = main.commands.search("");
        for (const int id : { command::setLoopFromSelection, command::setLoopStartAtPlayhead, command::setLoopEndAtPlayhead, command::clearLoop,
                              command::togglePunch, command::setPunchFromSelection, command::setPunchInAtPlayhead, command::setPunchOutAtPlayhead,
                              command::clearPunch, command::setProjectStartAtPlayhead, command::setProjectEndAtPlayhead,
                              command::projectEndFollowsContent })
            require(std::find(ids.begin(), ids.end(), id) != ids.end() && main.commands.find(id)->category == "Locators",
                    "Every locator action is a registry entry in Commands search");
        require(!main.commands.enabled(command::clearLoop) && !main.commands.enabled(command::clearPunch)
                    && !main.commands.enabled(command::projectEndFollowsContent),
                "Clear and follow-content need locators to act on");

        main.commandContextOverride = MainComponent::CommandContext::parts;
        require(main.commands.enabled(command::setLoopFromSelection) && main.commands.invoke(command::setLoopFromSelection)
                    && same(s.loopLocators(), 4, 12),
                "Set loop from selection spans the selected part");
        require(main.commands.invoke(command::setPunchFromSelection) && same(s.punchRange(), 4, 12), "Set punch from selection");
        main.commandContextOverride = MainComponent::CommandContext::tracks;
        require(!main.commands.enabled(command::setLoopFromSelection), "From selection needs a selection");
        main.commandContextOverride.reset();

        require(s.seek(6).wasOk() && main.commands.invoke(command::setLoopStartAtPlayhead) && same(s.loopLocators(), 6, 12),
                "Loop start at the playhead");
        require(s.seek(10).wasOk() && main.commands.invoke(command::setLoopEndAtPlayhead) && same(s.loopLocators(), 6, 10),
                "Loop end at the playhead");
        require(s.seek(5).wasOk() && main.commands.invoke(command::setLoopEndAtPlayhead) && same(s.loopLocators(), 6, 10),
                "A loop end before its start is refused");
        require(s.seek(7).wasOk() && main.commands.invoke(command::setPunchInAtPlayhead)
                    && s.seek(9).wasOk() && main.commands.invoke(command::setPunchOutAtPlayhead) && same(s.punchRange(), 7, 9),
                "Punch in and out at the playhead");
        require(s.seek(2).wasOk() && main.commands.invoke(command::setProjectStartAtPlayhead)
                    && s.seek(20).wasOk() && main.commands.invoke(command::setProjectEndAtPlayhead) && s.projectRange() == Range { 2, 20 },
                "Project start and end at the playhead");
        require(main.commands.invoke(command::projectEndFollowsContent) && s.projectRange() == Range { 2, 12 }, "End follows content");
        require(main.commands.invoke(command::clearLoop) && !s.loopLocators() && main.commands.invoke(command::clearPunch) && !s.punchRange(),
                "Clear loop and clear punch");

        require(main.commands.invoke(command::togglePunch) && s.punchEnabled() && main.punchButton.getToggleState(),
                "Toggle punch lights the transport glyph");
        bool locatorsSection = false, punchTicked = false;
        const auto menu = main.rulerRowsMenu();
        for (juce::PopupMenu::MenuItemIterator it(menu); it.next();)
        {
            locatorsSection |= it.getItem().isSectionHeader && it.getItem().text == "Locators";
            punchTicked |= it.getItem().itemID == command::togglePunch && it.getItem().isTicked;
        }
        require(locatorsSection && punchTicked, "Both rulers' menu lists the locators with the live punch tick");
        require(s.punchEnabled() && s.armedTrackIdentity() == juce::ValueTree() && s.record().failed(),
                "Punch on without a range refuses to record");
        main.punchButton.onClick();
        require(!s.punchEnabled() && !main.punchButton.getToggleState(), "The glyph toggles punch off");
    }

    static void run(const juce::File& directory)
    {
        arithmetic();
        session(directory);
        arrangementBand(directory);
        pianoRollBand(directory);
        commands(directory);
        std::cout << "PASS: D90 locators (model, both rulers, commands); punch capture is in TransportTests --recording\n";
    }
};
}
