#pragma once

static void checkTrackStates(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("TrackStates"));
    const auto first = session.trackIdentity(0);
    require(session.addTrack().wasOk(), "Second state target");
    const auto second = session.trackIdentity(1);
    require(session.addTrack().wasOk(), "Third state target");
    const auto third = session.trackIdentity(2);
    const auto notes = session.notes();
    require(session.setTrackState({first}, false, true).wasOk() && session.trackMuted(first), "Tracktion mute flag");
    require(session.setTrackState({first, second}, true, true).wasOk()
        && session.trackSoloed(first) && session.trackSoloed(second) && !session.trackSoloed(third)
        && session.trackMuted(first), "Additive solo preserves independent mute");
    require(session.undo() && !session.trackSoloed(first) && !session.trackSoloed(second)
        && session.trackMuted(first), "Batch solo undoes atomically");
    require(session.redo() && session.trackSoloed(first) && session.trackSoloed(second), "Solo redo");
    require(session.setTrackState({first, {}}, false, false).failed() && session.trackMuted(first), "Validate batch atomically");
    session.beginTrackStateGesture(false);
    require(session.setTrackState({first, second}, false, true).wasOk(), "Mixed state paint");
    juce::MessageManager::getInstance()->runDispatchLoopUntil(400);
    require(session.setTrackState({third, first, third}, false, true).wasOk(), "Skipped/revisited targets set rather than toggle");
    session.endTrackStateGesture();
    require(session.undo() && session.trackMuted(first) && !session.trackMuted(second)
        && !session.trackMuted(third), "Entire long gesture is one undo transaction");
    require(session.redo() && session.trackMuted(first) && session.trackMuted(second) && session.trackMuted(third), "Paint redo");
    require(session.notes().size() == notes.size(), "Track flags preserve note content");
    const auto file = directory.getChildFile("TrackStates.composer");
    require(session.save(file).wasOk() && session.open(file).wasOk(), "Track flags save/reopen");
    require(session.trackMuted(session.trackIdentity(0)) && session.trackSoloed(session.trackIdentity(0))
        && session.trackSoloed(session.trackIdentity(1)) && session.trackMuted(session.trackIdentity(2)), "Persist Tracktion mute/solo");
    require(session.setTrackState({first}, false, false).failed(), "Stale target never redirects after reopen");

    Arrangement arrangement(session);
    // Reproduce the real wiring: every committed change runs the application
    // refresh, which calls Timeline::cancel(). A sweep must survive that.
    int refreshCount = 0;
    arrangement.onChanged = [&]
    {
        ++refreshCount;
        arrangement.refresh();
    };
    arrangement.setSize(1000, 300);
    arrangement.refresh();
    juce::Viewport* viewport = nullptr;
    for (auto* child : arrangement.getChildren()) if (auto* v = dynamic_cast<juce::Viewport*>(child)) viewport = v;
    require(viewport != nullptr, "State paint viewport");
    auto* timeline = viewport->getViewedComponent();
    const auto find = [&](int row, bool solo) -> juce::Button*
    {
        int index = 0;
        for (auto* child : timeline->getChildren())
        {
            juce::Button* result = nullptr;
            for (auto* nested : child->getChildren())
                if (auto* b = dynamic_cast<juce::Button*>(nested); b && b->getButtonText() == (solo ? "S" : "M")) result = b;
            if (result && index++ == row) return result;
        }
        return nullptr;
    };
    const auto event = [&](juce::Button* source, juce::Point<float> point)
    {
        return juce::MouseEvent(juce::Desktop::getInstance().getMainMouseSource(), point,
            juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier), 1.0f, 0, 0, 0, 0,
            source, source, juce::Time::getCurrentTime(), point, juce::Time::getCurrentTime(), 1, false);
    };
    for (int i = 0; i < 3; ++i)
        require(session.setTrackHeight(session.trackIdentity(i), i == 0 ? 24 : i == 1 ? 83 : 152).wasOk(), "Variable paint heights");
    arrangement.refresh();
    const auto selected = session.selectedTrackIdentity();
    auto* source = find(0, false);
    auto* last = find(2, false);
    require(source && last && source->getWantsKeyboardFocus(), "Focusable independent M buttons");
    const auto centre = source->getLocalBounds().getCentre().toFloat();
    static_cast<juce::Component*>(source)->mouseDown(event(source, centre));
    require(!session.trackMuted(session.trackIdentity(0)), "Mouse press applies opposite initial state immediately");
    const auto end = source->getLocalPoint(last, last->getLocalBounds().getCentre()).toFloat();
    static_cast<juce::Component*>(source)->mouseDrag(event(source, end));
    static_cast<juce::Component*>(source)->mouseDrag(event(source, centre));
    static_cast<juce::Component*>(source)->mouseUp(event(source, {-100, -100}));
    for (int i = 0; i < 3; ++i) require(!session.trackMuted(session.trackIdentity(i)), "Fast forward/back sweep visits intermediate rows once");
    require(refreshCount == 1, "A sweep notifies the application once, on release, not per crossed row");
    require(session.selectedTrackIdentity() == selected, "Pointer state paint preserves selection");
    require(session.undo(), "UI paint undo");
    for (int i = 0; i < 3; ++i) require(session.trackMuted(session.trackIdentity(i)), "UI gesture one-step undo restores all rows");
    static_cast<juce::Component*>(source)->mouseDrag(event(source, end));
    require(session.trackMuted(session.trackIdentity(2)), "Release outside ends capture; later drag is inert");
    arrangement.refresh();
    source = find(0, true);
    const int beforeSoloGesture = refreshCount;
    static_cast<juce::Component*>(source)->mouseDown(event(source, centre));
    static_cast<juce::Component*>(source)->mouseUp(event(source, centre));
    require(!session.trackSoloed(session.trackIdentity(0)) && session.trackSoloed(session.trackIdentity(1)), "Solo pointer changes only solo, additively");
    require(refreshCount == beforeSoloGesture + 1, "Click also notifies once, after the transaction closes");
    require(session.trackMuted(session.trackIdentity(0)), "Solo sweep preserves mute flags");
    for (int height : trackHeight::presets)
    {
        session.setTrackHeight(session.trackIdentity(0), height);
        arrangement.refresh();
        for (bool solo : {false, true})
        {
            auto* b = find(0, solo);
            require(b && b->isVisible() && b->getWidth() >= 20 && b->getHeight() >= 20
                && b->getParentComponent()->getLocalBounds().contains(b->getBounds())
                && b->getTitle().contains(solo ? "Solo" : "Mute"), "Accessible M/S fits every D18 height");
        }
    }
    session.setTrackState({session.trackIdentity(0), session.trackIdentity(1), session.trackIdentity(2)}, false, false);
    for (int i = 0; i < 3; ++i) session.setTrackHeight(session.trackIdentity(i), 152);
    arrangement.refresh();
    viewport->setViewPosition(0, 0);
    source = find(0, false);
    static_cast<juce::Component*>(source)->mouseDown(event(source, centre));
    viewport->setViewPosition(0, 200);
    const auto scrolledEnd = source->getLocalPoint(find(2, false), find(2, false)->getLocalBounds().getCentre()).toFloat();
    static_cast<juce::Component*>(source)->mouseDrag(event(source, scrolledEnd));
    static_cast<juce::Component*>(source)->mouseUp(event(source, scrolledEnd));
    for (int i = 0; i < 3; ++i) require(session.trackMuted(session.trackIdentity(i)), "Scroll crossings include intermediate content rows even after the live refresh path runs");
    for (int i = 0; i < 3; ++i) session.setTrackHeight(session.trackIdentity(i), 24);
    arrangement.refresh();
    viewport->setViewPosition(0, 0);
    source = find(0, false);
    static_cast<juce::Component*>(source)->mouseDown(event(source, centre));
    // Moving through an unrelated column never paints that column or another row.
    const auto unrelated = source->getLocalPoint(find(2, true), find(2, true)->getLocalBounds().getCentre()).toFloat();
    static_cast<juce::Component*>(source)->mouseDrag(event(source, {unrelated.x + 80, centre.y}));
    static_cast<juce::Component*>(source)->mouseDrag(event(source, {unrelated.x + 80, unrelated.y}));
    require(session.trackMuted(session.trackIdentity(2)), "Unrelated controls/blank space do not paint other tracks");
    static_cast<juce::Component*>(source)->mouseUp(event(source, centre));
    source = find(0, false);
    static_cast<juce::Component*>(source)->mouseDown(event(source, centre));
    const auto removed = session.trackIdentity(2);
    require(session.deleteTrack(removed).wasOk(), "Delete during gesture");
    arrangement.refresh(); // Rebuild invalidates capture and its stable targets.
    source = find(0, false);
    const bool before = session.trackMuted(session.trackIdentity(1));
    static_cast<juce::Component*>(source)->mouseDrag(event(source, {centre.x, 200}));
    require(session.trackMuted(session.trackIdentity(1)) == before
        && session.setTrackState({removed}, false, false).failed(), "Deleted/rebuilt rows terminate gesture without retargeting");
    const auto image = arrangement.createComponentSnapshot(arrangement.getLocalBounds());
    juce::MemoryOutputStream output;
    require(juce::PNGImageFormat().writeImageToStream(image, output)
        && juce::File("/tmp/d21-controls.png").replaceWithData(output.getData(), output.getDataSize()), "Render M/S headers");
}
