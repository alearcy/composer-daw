#include "ArrangementTimeline.h"

namespace composer
{
void Arrangement::paint(juce::Graphics& g) { g.fillAll(palette::background); }

Arrangement::Arrangement(ProjectSession& s) : session(s), timeline(std::make_unique<Timeline>(*this))
{
    chordWrites = std::make_unique<ChordWriter>(session, *this);
    chordWrites->onDone = [this](const juce::Result& result) { apply(result); };
    for (auto* button : { &selectButton, &drawButton, &paintButton, &eraseButton, &cutButton, &glueButton, &shapeButton })
    {
        // Icon-only tools: the active tool is a glyph colour, never a filled tile or underline.
        addAndMakeVisible(button);
        button->setClickingTogglesState(true);
        button->setRadioGroupId(2);
    }
    selectButton.setToggleState(true, juce::dontSendNotification);
    // D49: the Durata seed for inline Draw and Paint, the same values as the editor's.
    addChildComponent(noteLengthBox);
    noteLengthBox.setTitle("Inline note length");
    noteLengthBox.setTooltip("Length of new inline notes (shared with the MIDI editor)");
    noteLengthBox.addItemList({ "1/16", "1/8", "1/4", "1/2", "1 bar" }, 1);
    noteLengthBox.setSelectedId(3, juce::dontSendNotification);
    noteLengthBox.onChange = [this]
    {
        const double values[] { 0.25, 0.5, 1, 2, 4 };
        if (onNoteLength && noteLengthBox.getSelectedItemIndex() >= 0) onNoteLength(values[noteLengthBox.getSelectedItemIndex()]);
    };
    selectButton.onClick = [this] { setTool(Tool::select); };
    drawButton.onClick = [this] { setTool(Tool::draw); };
    paintButton.onClick = [this] { setTool(Tool::paint); };
    eraseButton.onClick = [this] { setTool(Tool::erase); };
    cutButton.onClick = [this] { setTool(Tool::cut); };
    glueButton.onClick = [this] { setTool(Tool::glue); };
    shapeButton.onClick = [this] { setTool(Tool::shape); };
    addAndMakeVisible(shapeMenu);
    shapeMenu.onCommand = [this](int id)
    {
        if (onCommand) onCommand(id);
        setTool(Tool::shape);
    };
    shapeMenu.shortcut = [this](int id) { return commandShortcut ? commandShortcut(id) : juce::String(); };
    // D61.3 review: the project grid, as the MIDI editor's tool row shows it (the owner wires the two boxes).
    addAndMakeVisible(gridBox);
    addAndMakeVisible(gridFeelBox);
    // As in the MIDI editor: the boxes are the snap grid, not the Shape period.
    addAndMakeVisible(snapLabel);
    snapLabel.setColour(juce::Label::textColourId, palette::secondary);
    snapLabel.setFont(style::font(12.0f));
    for (auto* button : { &fitWidthButton, &fitHeightButton })
    {
        addAndMakeVisible(button);
        button->setMouseClickGrabsKeyboardFocus(false);
    }
    fitWidthButton.onClick = [this] { fitWidth(); };
    fitHeightButton.onClick = [this] { fitHeight(); };
    addAndMakeVisible(gainLinesButton);
    gainLinesButton.setMouseClickGrabsKeyboardFocus(false);
    gainLinesButton.onClick = [this] { if (onCommand) onCommand(command::showGainLines); else setShowGainLines(!session.showGainLines()); };
    // D05 refinement: the waveform zoom glyph fills the scroll bars' corner; secondary at ×1, accent above.
    waveformZoomButton.setRestColour(palette::secondary);
    waveformZoomButton.setMouseClickGrabsKeyboardFocus(false);
    waveformZoomButton.setWantsKeyboardFocus(false);
    waveformZoomButton.onClick = [this] { showWaveformZoom(); };
    addAndMakeVisible(waveformZoomButton);
    scrollBars.setCorner(&waveformZoomButton);
    addAndMakeVisible(viewport);
    addChildComponent(importProgress); // D05: over the viewport, so the timeline's ghost rows never cover it
    importProgress.onCancel = [this] { if (onCancelImport) onCancelImport(); };
    viewport.onScroll = [this]
    {
        // D105: a scroll near the axis window's edge moves the window (layoutAxis does nothing otherwise).
        if (!layingAxis && timeline->getWidth() >= Timeline::axisWindow) layoutAxis(horizontalView());
        timeline->updateControls(false);
        timeline->repaint();
        updateFitButtons();
    };
    scrollBars.horizontalAxis = [this]
    { return std::pair<double, double>(std::max<double>(timeline->getWidth(), std::round(timeline->labelWidth + timeline->axisEnd * timeline->scale)), horizontalView()); };
    scrollBars.onHorizontalScroll = [this](double x) { layoutAxis(x); };
    viewport.onWheel = [this](const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
    {
        // D49: a plain wheel over an inline part scrolls its track's pitches instead of the rows.
        if (!e.mods.isAnyModifierKeyDown() && timeline->wheelInline(e.getEventRelativeTo(timeline.get()).position, wheel)) return true;
        return scrollBars.wheel(e, wheel);
    };
    viewport.setViewedComponent(timeline.get(), false);
    scrollBars.onZoom = [this](bool vertical, double steps, std::optional<juce::Point<int>> anchor)
    {
        if (vertical) zoomTracks(steps > 0, anchor ? std::optional<int>(anchor->y) : std::nullopt);
        else zoom(std::pow(1.25, steps), anchor ? std::optional<int>(anchor->x) : std::nullopt);
    };
    refresh();
}
Arrangement::~Arrangement() { viewport.setViewedComponent(nullptr, false); }
style::Icon Arrangement::currentToolIcon() const
{
    switch (tool)
    {
        case Tool::draw: return style::Icon::draw;
        case Tool::paint: return style::Icon::paint;
        case Tool::erase: return style::Icon::erase;
        case Tool::cut: return style::Icon::scissors;
        case Tool::glue: return style::Icon::glue;
        case Tool::shape: return style::Icon::shape;
        case Tool::select: break;
    }
    return style::Icon::select;
}
void Arrangement::setTool(Tool value)
{
    timeline->cancel();
    tool = value;
    // The pointer follows the tool immediately, even before the mouse moves again.
    timeline->setMouseCursor(style::toolCursor(currentToolIcon()));
    const bool selects = tool == Tool::select || tool == Tool::cut || tool == Tool::glue || tool == Tool::shape;
    timeline->lane.setTool(tool == Tool::erase ? TempoLane::Tool::erase : selects ? TempoLane::Tool::select : TempoLane::Tool::draw);
    timeline->markers.setTool(tool == Tool::erase ? MarkerLanes::Tool::erase : selects ? MarkerLanes::Tool::select : MarkerLanes::Tool::draw);
    timeline->lane.setToolCursor(style::toolCursor(currentToolIcon()));
    timeline->markers.setToolCursor(style::toolCursor(currentToolIcon()));
    timeline->chords.setTool(tool == Tool::erase ? ChordLane::Tool::erase : selects ? ChordLane::Tool::select : ChordLane::Tool::draw);
    timeline->chords.setToolCursor(style::toolCursor(currentToolIcon()));
    timeline->transposition.setTool(tool == Tool::erase ? TransposeLane::Tool::erase : selects ? TransposeLane::Tool::select : TransposeLane::Tool::draw);
    timeline->transposition.setToolCursor(style::toolCursor(currentToolIcon()));
    timeline->blocks.setToolCursor(style::toolCursor(currentToolIcon()));
    selectButton.setToggleState(tool == Tool::select, juce::dontSendNotification);
    drawButton.setToggleState(tool == Tool::draw, juce::dontSendNotification);
    paintButton.setToggleState(tool == Tool::paint, juce::dontSendNotification);
    eraseButton.setToggleState(tool == Tool::erase, juce::dontSendNotification);
    cutButton.setToggleState(tool == Tool::cut, juce::dontSendNotification);
    glueButton.setToggleState(tool == Tool::glue, juce::dontSendNotification);
    shapeButton.setToggleState(tool == Tool::shape, juce::dontSendNotification);
    if (tool == Tool::select || tool == Tool::draw) timeline->partKeyboardTarget = true;
    timeline->repaint();
}
void Arrangement::cutParts(std::vector<juce::ValueTree> parts, std::vector<double> beats)
{
    if (parts.empty() || beats.empty()) return;
    if (!session.splitCrossesNotes(parts, beats))
    {
        apply(session.splitParts(parts, beats, true));
        return;
    }
    juce::Component::SafePointer<Arrangement> safe(this);
    cutConfirmation = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
        .withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle("Notes cross the cut")
        .withMessage("Cut the crossing notes at the line, or keep each one whole in the part where it starts?")
        .withAssociatedComponent(this).withButton("Split notes", 1).withButton("Keep notes whole", 2).withButton("Cancel", 0),
        [safe, parts = std::move(parts), beats = std::move(beats)](int result)
        { if (safe && result != 0) safe->apply(safe->session.splitParts(parts, beats, result == 1)); });
}
void Arrangement::splitAtPlayhead()
{
    auto targets = session.selectedArrangementParts();
    if (targets.empty())
        for (const auto& part : session.parts())
            if (part.track == session.selectedTrackIndex()) targets.push_back(part.identity);
    cutParts(targets, { session.positionInBeats() });
}
void Arrangement::addTrackNow() { apply(session.addTrack()); }
void Arrangement::addPartNow()
{
    const auto track = session.selectedTrackIndex();
    double end = 0;
    for (const auto& part : session.parts()) if (part.track == track) end = std::max(end, part.start + part.length);
    timeline->partKeyboardTarget = true;
    apply(session.addPart(track, end));
}
int Arrangement::trackColumnWidth() const { return timeline->labelWidth; }
void Arrangement::setTrackColumnWidth(int width)
{
    // The column stops growing so that at least the documented minimum header width stays as
    // musical canvas. D25's inspector column is outside this viewport, so the remainder is the
    // design's minimum canvas, not a copy of the old window geometry.
    const int canvasFloor = style::metrics::minimumHeaderWidth;
    const int value = std::clamp(width, 130, std::max(130, std::min(600, viewport.getMaximumVisibleWidth() - canvasFloor)));
    const int delta = value - timeline->labelWidth;
    timeline->labelWidth = value;
    timeline->setSize(std::max(viewport.getMaximumVisibleWidth(), timeline->getWidth() + delta), timeline->getHeight());
    timeline->updateControls();
    timeline->repaint();
}
void Arrangement::updateTrackControls() { timeline->updateControls(); }
void Arrangement::focusTrackSearch() { timeline->search.grabKeyboardFocus(); }
bool Arrangement::trackSearchFocused() const { return timeline->search.hasKeyboardFocus(true); }
juce::String Arrangement::trackSearchText() const { return timeline->search.getText(); }
void Arrangement::setTrackSearchText(const juce::String& text)
{
    // JUCE posts the field's change message; the filter follows at once.
    timeline->search.setSearchText(text);
    timeline->applySearch();
}
void Arrangement::showAddTrackMenu()
{
    // D101: the Tracks menu's creation commands, in its order, with their live bindings.
    auto menu = trackCreationMenu::build(commandShortcut, false);
    auto& anchor = timeline->addButton;
    menu.showMenuAsync(menuAnchor::options(menuAnchor::onScreen(anchor) ? &anchor : nullptr),
        [safe = juce::Component::SafePointer<Arrangement>(this)](int id)
        {
            if (safe == nullptr || id == 0) return;
            // A new track always shows: an active search would hide it. The timeline takes focus so the
            // creation command (unavailable while a text field has focus) runs.
            safe->setTrackSearchText({});
            safe->focusTimeline();
            if (safe->onCommand) safe->onCommand(id);
        });
}
void Arrangement::updateCommandHints()
{
    timeline->updateControls();
    {
        const auto find = commandShortcut ? commandShortcut(command::findTrack) : juce::String();
        timeline->search.setTextToShowWhenEmpty("Find track", palette::secondary);
        timeline->search.setShortcutHint(find);
        timeline->addButton.setTooltip(withShortcut("Add track", commandShortcut ? commandShortcut(command::showAddTrackMenu) : juce::String(), "  ("));
    }
    if (!commandShortcut) return;
    const auto hint = [this](juce::Button& button, int id)
    { button.setTooltip(withShortcut(button.getTitle(), commandShortcut(id), "  (")); };
    hint(selectButton, command::arrangementSelect); hint(drawButton, command::arrangementDraw);
    hint(paintButton, command::arrangementPaint); hint(eraseButton, command::arrangementErase); hint(cutButton, command::arrangementCut);
    hint(glueButton, command::arrangementGlue);
    hint(shapeButton, command::arrangementShape);
    hint(fitWidthButton, command::fitArrangementWidth); hint(fitHeightButton, command::fitArrangementHeight);
    hint(gainLinesButton, command::showGainLines);
    updateWaveformZoomButton();
}
void Arrangement::updateWaveformZoomButton()
{
    const auto factor = session.waveformZoom();
    waveformZoomButton.setToggleState(factor > ProjectSession::minWaveformZoom, juce::dontSendNotification);
    waveformZoomButton.setTooltip(withShortcut("Waveform zoom " + WaveformZoomView::text(factor),
                                               commandShortcut ? commandShortcut(command::waveformZoom) : juce::String(), "  ("));
}
void Arrangement::setWaveformZoom(double factor)
{
    session.setWaveformZoom(factor);
    updateWaveformZoomButton();
    if (auto* view = waveformZoomView(); view != nullptr && std::abs(view->factor() - session.waveformZoom()) > 1.0e-9)
        view->setFactor(session.waveformZoom());
    timeline->repaint();
}
WaveformZoomView* Arrangement::waveformZoomView() const
{
    return waveformZoomBox != nullptr ? dynamic_cast<WaveformZoomView*>(waveformZoomBox->getChildComponent(0)) : nullptr;
}
void Arrangement::showWaveformZoom()
{
    if (waveformZoomBox != nullptr) { waveformZoomBox->dismiss(); return; }
    auto view = std::make_unique<WaveformZoomView>(session.waveformZoom());
    juce::Component::SafePointer<Arrangement> safe(this);
    view->onChange = [safe](double factor) { if (safe) safe->setWaveformZoom(factor); };
    auto& box = juce::CallOutBox::launchAsynchronously(std::move(view), waveformZoomButton.getScreenBounds(), nullptr);
    box.setLookAndFeel(&getLookAndFeel());
    waveformZoomBox = &box;
}
juce::String Arrangement::audioPartTooltip(const juce::ValueTree& identity) const
{
    const auto view = session.audioPart(identity);
    if (!view || view->missing) return {};
    const auto name = session.partName(identity);
    auto text = name;
    if (view->reversed) text << juce::String::fromUTF8(" · Reversed");
    if (std::abs(view->stretch - 1.0) > 1.0e-6) text << juce::String::fromUTF8(" · Stretch ") << juce::roundToInt(view->stretch * 100.0) << " %";
    // D75: a mode other than Polyphonic, as the name row shows it, and what it does.
    if (view->originalSeconds > 0 && view->araPlugin.isEmpty() && view->stretchMode != stretch::Mode::polyphonic)
        text << juce::String::fromUTF8(" · ") << stretch::nameOf(view->stretchMode) << (view->stretchModeOwn ? "" : " (Auto)")
             << juce::String::fromUTF8(" — ") << stretch::engineOf(view->stretchMode);
    if (std::abs(view->gainDb) >= 0.05) text << juce::String::fromUTF8(" · Gain ") << Timeline::gainText(view->gainDb);
    // D87: "… · ARA: Melodyne", or "… · ARA: VocAlign Ultra is not installed · Plays the original audio".
    if (view->araPlugin.isNotEmpty())
    {
        text << juce::String::fromUTF8(" · ARA: ") << view->araPlugin;
        if (view->araProblem.isNotEmpty()) text << " " << view->araProblem << juce::String::fromUTF8(" · Plays the original audio");
    }
    if (view->araRenderedFrom.isNotEmpty()) text << juce::String::fromUTF8(" · ARA: ") << view->araRenderedFrom << ", rendered";
    return text == name ? juce::String() : text;
}
AudioProcessView* Arrangement::audioProcessView() const
{
    return processBox != nullptr ? dynamic_cast<AudioProcessView*>(processBox->getChildComponent(0)) : nullptr;
}
void Arrangement::launchAudioProcess(std::unique_ptr<juce::Component> view, const std::vector<std::pair<juce::ValueTree, audioAnalysis::Region>>& regions)
{
    // Hung from the part that starts first; one scrolled out of view leaves the call-out over the timeline.
    std::optional<PartInfo> anchor;
    for (const auto& part : session.parts())
        for (const auto& entry : regions)
            if (part.identity == entry.first && (!anchor || part.start < anchor->start)) anchor = part;
    auto area = timeline->getScreenBounds().withSizeKeepingCentre(1, 1);
    if (anchor)
    {
        const auto local = timeline->bounds(*anchor).toNearestInt().getIntersection(timeline->getLocalBounds());
        if (!local.isEmpty()) area = timeline->localAreaToGlobal(local.withWidth(std::min(local.getWidth(), 120)));
    }
    auto& box = juce::CallOutBox::launchAsynchronously(std::move(view), area, nullptr);
    box.setLookAndFeel(&getLookAndFeel());
    processBox = &box;
}
void Arrangement::setShowGainLines(bool shown)
{
    session.setShowGainLines(shown);
    gainLinesButton.setToggleState(shown, juce::dontSendNotification);
    timeline->repaint();
}
void Arrangement::showPartGain()
{
    if (processBox != nullptr) return;
    std::vector<PartGainView::Part> parts;
    std::optional<PartInfo> anchor;
    const auto selection = session.selectedArrangementParts();
    for (const auto& part : session.parts())
    {
        if (std::find(selection.begin(), selection.end(), part.identity) == selection.end()) continue;
        if (!part.audio || !session.canEditGainCurve(part.identity) || session.isAudioTakePart(part.identity)) continue;
        parts.push_back({ part.identity, part.name, session.partGainDb(part.identity) });
        if (!anchor || part.start < anchor->start) anchor = part;
    }
    if (parts.empty()) return;
    // The anchor part's gain is the one the slider shows.
    std::stable_partition(parts.begin(), parts.end(), [&anchor](const auto& p) { return p.identity == anchor->identity; });
    auto view = std::make_unique<PartGainView>(std::move(parts));
    juce::Component::SafePointer<Arrangement> safe(this);
    view->onChange = [safe](std::vector<std::pair<juce::ValueTree, double>> gains, bool continuing)
    {
        if (!safe) return;
        const auto result = safe->session.changeAudioPartGains(gains, continuing);
        if (result.failed() && safe->onError) safe->onError(result.getErrorMessage());
        safe->timeline->repaint();
        if (safe->onChanged) safe->onChanged();
    };
    auto area = timeline->getScreenBounds().withSizeKeepingCentre(1, 1);
    const auto local = timeline->bounds(*anchor).toNearestInt().getIntersection(timeline->getLocalBounds());
    if (!local.isEmpty()) area = timeline->localAreaToGlobal(local.withWidth(std::min(local.getWidth(), 120)));
    auto& box = juce::CallOutBox::launchAsynchronously(std::move(view), area, nullptr);
    box.setLookAndFeel(&getLookAndFeel());
    processBox = &box;
}
void Arrangement::showNormalise()
{
    if (processBox != nullptr) return;
    const auto regions = session.audioAnalysisRegions(session.selectedArrangementParts());
    if (regions.empty()) return;
    std::vector<juce::String> names;
    for (const auto& entry : regions) names.push_back(session.partName(entry.first));
    auto view = std::make_unique<NormaliseView>(regions, names, audioAnalysis::loadNormalise(session.applicationSettings()));
    juce::Component::SafePointer<Arrangement> safe(this);
    view->onSettings = [safe](const audioAnalysis::NormaliseSettings& s) { if (safe) audioAnalysis::save(safe->session.applicationSettings(), s); };
    view->onApply = [safe](std::vector<std::pair<juce::ValueTree, double>> gains)
    {
        if (!safe) return;
        const auto result = safe->session.setAudioPartGains(gains);
        if (result.failed() && safe->onError) safe->onError(result.getErrorMessage());
        safe->refresh();
        if (safe->onChanged) safe->onChanged();
    };
    launchAudioProcess(std::move(view), regions);
}
void Arrangement::showStripSilence()
{
    if (processBox != nullptr) return;
    const auto regions = session.audioAnalysisRegions(session.selectedArrangementParts());
    if (regions.empty()) return;
    std::vector<juce::String> names;
    for (const auto& entry : regions) names.push_back(session.partName(entry.first));
    auto view = std::make_unique<StripSilenceView>(regions, names, audioAnalysis::loadStrip(session.applicationSettings()));
    juce::Component::SafePointer<Arrangement> safe(this);
    view->onSettings = [safe](const audioAnalysis::StripSettings& s) { if (safe) audioAnalysis::save(safe->session.applicationSettings(), s); };
    view->onPreview = [safe](std::optional<std::pair<std::vector<ProjectSession::StripPlan>, double>> preview)
    {
        if (!safe) return;
        if (!preview) safe->stripPreview.reset();
        else
        {
            StripPreview next;
            next.thresholdDb = preview->second;
            for (auto& plan : preview->first) next.parts.emplace_back(plan.part, plan.kept);
            safe->stripPreview = std::move(next);
        }
        safe->timeline->repaint();
    };
    view->onApply = [safe](std::vector<ProjectSession::StripPlan> plans, double fadeIn, double fadeOut)
    {
        if (!safe) return;
        safe->stripPreview.reset();
        const auto result = safe->session.stripSilence(plans, fadeIn, fadeOut);
        if (result.failed() && safe->onError) safe->onError(result.getErrorMessage());
        safe->refresh();
        if (safe->onChanged) safe->onChanged();
    };
    launchAudioProcess(std::move(view), regions);
}
bool Arrangement::fitActive(int id) const
{
    const auto width = id == command::fitArrangementWidth;
    const auto& fits = session.arrangementFits();
    const auto& after = width ? fits.afterWidth : fits.afterHeight;
    if (!after.active) return false;
    std::vector<juce::String> tracks;
    for (const auto& entry : after.heights) tracks.push_back(entry.first);
    auto now = fitState(width, tracks);
    now.active = true;
    return now == after;
}
void Arrangement::updateFitButtons()
{
    fitWidthButton.setToggleState(fitActive(command::fitArrangementWidth), juce::dontSendNotification);
    fitHeightButton.setToggleState(fitActive(command::fitArrangementHeight), juce::dontSendNotification);
}
bool Arrangement::editVelocity() { return timeline->editSelectedVelocity(); }
bool Arrangement::noteKeysTarget() const { return timeline->partKeyboardTarget && timeline->noteKeyboardTarget; }
void Arrangement::toggleInlineEditing(bool velocityLane)
{
    auto targets = session.selectedTrackIdentities();
    std::erase_if(targets, [this, velocityLane](const auto& track)
                  { return velocityLane ? !session.inlineEditing(track) : !session.canAcceptMidiParts(track); });
    if (targets.empty()) return;
    const auto on = [this, velocityLane](const auto& track)
    { return velocityLane ? session.inlineVelocityLane(track) : session.inlineEditing(track); };
    const bool enable = !std::all_of(targets.begin(), targets.end(), on);
    if (velocityLane) session.setInlineVelocityLane(targets, enable);
    else session.setInlineEditing(targets, enable);
    timeline->cancel();
    if (onChanged) onChanged();
}
bool Arrangement::partKeysTarget() const { return timeline->partKeyboardTarget; }
void Arrangement::focusTimeline() { if (timeline->isShowing()) timeline->grabKeyboardFocus(); }
bool Arrangement::tempoKeysTarget() const { return timeline->lane.hasKeyboardFocus(false); }
bool Arrangement::tempoHasSelection() const { return timeline->lane.hasSelection(); }
void Arrangement::focusTempo() { if (timeline->lane.isShowing()) timeline->lane.grabKeyboardFocus(); }
bool Arrangement::markerKeysTarget() const { return timeline->markers.hasKeyboardFocus(false); }
bool Arrangement::markerHasSelection() const { return !timeline->markers.selectedMarkers().empty(); }
std::vector<int> Arrangement::selectedMarkers() const { return timeline->markers.selectedMarkers(); }
void Arrangement::selectMarkers(std::vector<int> ids) { timeline->markers.select(std::move(ids)); }
bool Arrangement::chordKeysTarget() const { return timeline->chords.hasKeyboardFocus(false); }
bool Arrangement::chordHasSelection() const { return !timeline->chords.selectedChords().empty(); }
bool Arrangement::chordCanPaste() const { return timeline->chords.canPaste(); }
ChordLane& Arrangement::chordLane() const { return timeline->chords; }
bool Arrangement::transposeKeysTarget() const { return timeline->transposition.hasKeyboardFocus(false); }
bool Arrangement::transposeHasSelection() const { return !timeline->transposition.selectedEvents().empty(); }
TransposeLane& Arrangement::transposeLane() const { return timeline->transposition; }
void Arrangement::writeChords(const juce::ValueTree& track, std::vector<chord::Event> events, const juce::ValueTree& part, bool dialog)
{
    if (dialog) chordWrites->open(track, std::move(events));
    else chordWrites->write(track, std::move(events), part);
}
std::vector<int> Arrangement::takeLaneRows() const
{
    std::vector<int> result;
    for (int r = 0; r < static_cast<int>(timeline->rows.size()); ++r)
        if (timeline->rows[static_cast<size_t>(r)].takeLane()) result.push_back(r);
    return result;
}
juce::Button* Arrangement::takesChip(const juce::ValueTree& track) const
{
    for (auto& c : timeline->controls) if (c->target == track) return &c->takesToggle;
    return nullptr;
}
juce::Button* Arrangement::takeLaneHeader(const juce::ValueTree& track, int take) const
{
    const auto it = timeline->takeHeaders.find(Timeline::laneID(track, "take:" + juce::String(take)));
    return it == timeline->takeHeaders.end() ? nullptr : it->second.get();
}
juce::Point<float> Arrangement::takeLanePoint(int row, double beat) const
{
    return { static_cast<float>(timeline->xOfBeatExact(beat)), static_cast<float>(timeline->top(row) + 20) };
}
juce::Point<float> Arrangement::takeLaneSeam(int row, double beat) const
{
    return { static_cast<float>(timeline->xOfBeatExact(beat)), static_cast<float>(timeline->top(row) + timeline->height(row)) };
}
void Arrangement::takeLaneHeaderAction(const juce::ValueTree& track, int take, bool rename) const
{
    const auto found = timeline->takeHeaders.find(timeline->laneID(track, "take:" + juce::String(take)));
    if (found == timeline->takeHeaders.end()) return;
    if (auto& header = *found->second; rename) { if (header.onRename) header.onRename(); }
    else if (header.onUse) header.onUse();
}
juce::TextEditor* Arrangement::nameField() const { return timeline->nameEditor.isVisible() ? &timeline->nameEditor : nullptr; }
std::optional<std::pair<juce::ValueTree, int>> Arrangement::focusedTakeLane() const
{
    if (timeline == nullptr || timeline->focusedTakeIndex < 0 || !timeline->focusedTakeTrack.isValid()) return std::nullopt;
    if (session.trackTakeCount(timeline->focusedTakeTrack) <= timeline->focusedTakeIndex) return std::nullopt;
    return std::pair { timeline->focusedTakeTrack, timeline->focusedTakeIndex };
}
std::optional<std::pair<juce::ValueTree, double>> Arrangement::focusedCompCut() const
{
    if (timeline == nullptr || !timeline->focusedCut) return std::nullopt;
    const auto& [part, beat] = *timeline->focusedCut;
    for (const auto& cut : session.compCrossfades(part))
        if (std::abs(cut.beat - beat) < 1.0e-6) return timeline->focusedCut;
    return std::nullopt;
}
void Arrangement::editTake(const juce::ValueTree& part, int take)
{
    const auto result = session.editTake(part, take);
    apply(result);
    if (result.failed()) return;
    refresh();
    if (onOpenEditor) onOpenEditor();
}
void Arrangement::showTakeLaneMenu(juce::Point<int> position)
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&getLookAndFeel());
    const auto add = [&](int id, const juce::String& label, bool danger = false)
    {
        juce::PopupMenu::Item item(label);
        item.itemID = id;
        item.isEnabled = !session.isRecording();
        if (danger) item.colour = palette::danger;
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(id);
        menu.addItem(std::move(item));
    };
    // D76 board "Gestures, menus and states" D: an audio lane adds Solo take and Reset take gain, and has no editor.
    bool audio = false;
    if (const auto lane = focusedTakeLane())
        for (const auto& part : session.partsWithTake(lane->first, lane->second)) audio |= session.isAudioTakePart(part);
    add(command::takeUseWhole, "Use whole take");
    if (audio)
    {
        juce::PopupMenu::Item solo("Solo take");
        solo.itemID = command::takeSolo;
        if (const auto lane = focusedTakeLane()) solo.isTicked = session.soloTake(lane->first) == lane->second;
        if (commandShortcut) solo.shortcutKeyDescription = commandShortcut(command::takeSolo);
        menu.addItem(std::move(solo));
        const auto lane = focusedTakeLane();
        juce::PopupMenu::Item reset("Reset take gain");
        reset.itemID = command::takeResetGain;
        reset.isEnabled = lane && std::abs(session.takeGain(lane->first, lane->second)) > 1.0e-9 && !session.isRecording();
        if (commandShortcut) reset.shortcutKeyDescription = commandShortcut(command::takeResetGain);
        menu.addItem(std::move(reset));
        menu.addSeparator();
    }
    add(command::takeRename, juce::String::fromUTF8("Rename\xe2\x80\xa6"));
    if (!audio) add(command::takeEdit, "Edit in editor");
    add(command::takeToNewTrack, "Take to new track");
    menu.addSeparator();
    add(command::takeDelete, "Delete take", true);
    juce::Component::SafePointer<Arrangement> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ position.x, position.y, 1, 1 }),
                       [safe](int id) { if (safe && id != 0) safe->performCommand(id); });
}
void Arrangement::performCommand(int id)
{
    timeline->endStatePaint();
    // D61: a lane pressed last takes the track height presets and steps, exactly like a track.
    if (id >= command::trackMicro && id <= command::trackHeightDecrease && timeline->laneKeyboardTarget)
        if (const auto lane = focusedAutomationLane())
        {
            int height = session.automationLaneDefault;
            for (const auto& open : session.automationLanes(lane->first)) if (open.key == lane->second) height = open.height;
            const int value = id >= command::trackMicro && id <= command::trackJumbo
                ? trackHeight::presets[static_cast<size_t>(id - command::trackMicro)]
                : std::clamp(height + (id == command::trackHeightIncrease ? trackHeight::step : -trackHeight::step),
                             trackHeight::minimum, trackHeight::maximum);
            apply(session.setAutomationLaneHeight(lane->first, lane->second, value));
            refresh();
            return;
        }
    // D66 addition: and so does a take lane pressed last.
    if (id >= command::trackMicro && id <= command::trackHeightDecrease)
        if (const auto lane = focusedTakeLane())
        {
            const int height = session.takeLaneHeight(lane->first, lane->second);
            const int value = id >= command::trackMicro && id <= command::trackJumbo
                ? trackHeight::presets[static_cast<size_t>(id - command::trackMicro)]
                : std::clamp(height + (id == command::trackHeightIncrease ? trackHeight::step : -trackHeight::step),
                             trackHeight::minimum, trackHeight::maximum);
            timeline->cancel();
            apply(session.setTakeLaneHeight(lane->first, lane->second, value));
            refresh();
            return;
        }
    if (id >= command::trackMicro && id <= command::trackHeightDecrease)
    {
        timeline->cancel();
        applyHeightCommand(id, session.selectedTrackIdentity());
        return;
    }
    if (id == command::takeRename || id == command::takeEdit)
    {
        const auto lane = focusedTakeLane();
        if (!lane) { if (onError) onError("Press a take lane first."); return; }
        if (id == command::takeRename) { timeline->beginTakeRename(lane->first, lane->second); return; }
        // The part pressed on the lane, else the selected part holding the take, else the first one.
        const auto holders = session.partsWithTake(lane->first, lane->second);
        auto target = holders.empty() ? juce::ValueTree() : holders.front();
        if (std::find(holders.begin(), holders.end(), session.selectedPart()) != holders.end()) target = session.selectedPart();
        if (std::find(holders.begin(), holders.end(), timeline->focusedTakePart) != holders.end()) target = timeline->focusedTakePart;
        if (target.isValid()) editTake(target, lane->second);
        return;
    }
    // D66: the take commands act on the take lane pressed last (Flatten on the selected parts with takes, else
    // on that lane's track); Show take lanes on the selected track.
    if (id == command::takeLanes)
    {
        const auto track = session.selectedTrackIdentity();
        session.setTakeLanesShown(track, !session.takeLanesShown(track));
        refresh();
        if (onChanged) onChanged();
        return;
    }
    // D76: Solo take and Reset take gain on the take lane pressed last.
    if (id == command::takeSolo || id == command::takeResetGain)
    {
        const auto lane = focusedTakeLane();
        if (!lane) { if (onError) onError("Press a take lane first."); return; }
        if (id == command::takeSolo)
            apply(session.setSoloTake(lane->first, session.soloTake(lane->first) == lane->second ? std::nullopt : std::optional<int>(lane->second)));
        else apply(session.setTakeGain(lane->first, lane->second, 0));
        refresh();
        if (onChanged) onChanged();
        return;
    }
    if (id == command::takeUseWhole || id == command::takeDelete || id == command::takeToNewTrack || id == command::takeFlatten)
    {
        const auto lane = focusedTakeLane();
        if (id == command::takeFlatten)
        {
            std::vector<juce::ValueTree> targets;
            for (const auto& part : session.selectedParts()) if (session.partTakeCount(part) >= 2) targets.push_back(part);
            if (targets.empty() && lane) for (const auto& part : session.partsWithTake(lane->first, 1)) targets.push_back(part);
            apply(session.flattenComp(targets));
        }
        else if (!lane) { if (onError) onError("Press a take lane first."); return; }
        else
        {
            const auto parts = session.partsWithTake(lane->first, lane->second);
            apply(id == command::takeUseWhole ? session.useWholeTake(parts, lane->second)
                  : id == command::takeDelete ? session.deleteTake(parts, lane->second)
                                              : session.takeToNewTrack(parts, lane->second));
            if (id == command::takeDelete) timeline->focusedTakeIndex = -1;
        }
        refresh();
        if (onChanged) onChanged();
        return;
    }
    switch (id)
    {
        case command::trackMute: timeline->toggleState(session.selectedTrackIdentity(), false); break;
        case command::trackSolo: timeline->toggleState(session.selectedTrackIdentity(), true); break;
        case command::chooseTrackColour: chooseTrackColour(session.selectedTrackIdentity()); break;
        case command::resetTrackColour: apply(session.resetTrackColour(session.selectedTrackIdentity())); break;
        case command::addTrack: addTrackNow(); break;
        case command::addAudioTrack: apply(session.addAudioTrack()); break;
        case command::addPart: addPartNow(); break;
        case command::renameTrack: renameTrack(session.selectedTrackIdentity()); break;
        case command::renamePart: renamePart(session.activeArrangementPart()); break;
        case command::arrangementSelect: setTool(Tool::select); break;
        case command::arrangementDraw: setTool(Tool::draw); break;
        case command::arrangementPaint: setTool(Tool::paint); break;
        case command::arrangementErase: setTool(Tool::erase); break;
        case command::arrangementCut: setTool(Tool::cut); break;
        case command::arrangementGlue: setTool(Tool::glue); break;
        case command::arrangementShape: setTool(Tool::shape); break;
        case command::insertTempoPoint: timeline->lane.insertAtPlayhead(); break;
        case command::editTempoPoint: timeline->lane.editSelected(); break;
        case command::tempoPointRamp: timeline->lane.toggleRamp(); break;
        case command::collapseTempoTrack: timeline->lane.toggleCollapsed(); break;
        case command::addMarkerAtPlayhead: timeline->markers.addAtPlayhead(); break;
        case command::addMarkerTrack: timeline->markers.addLane(); break;
        case command::renameMarker: timeline->markers.renameSelected(); break;
        case command::toggleMarkerLock: timeline->markers.toggleLockSelected(); break;
        case command::setLoopToMarkerRange: timeline->markers.loopSelected(); break;
        case command::chooseMarkerTrackColour: timeline->markers.chooseLaneColour(); break;
        case command::resetMarkerTrackColour: timeline->markers.resetLaneColour(); break;
        case command::moveMarkerTrackUp: timeline->markers.moveLane(-1); break;
        case command::moveMarkerTrackDown: timeline->markers.moveLane(1); break;
        case command::chooseMarkerColour: timeline->markers.chooseMarkerColour(); break;
        case command::resetMarkerColour: timeline->markers.resetMarkerColour(); break;
        case command::addChordAtPlayhead: timeline->chords.addAtPlayhead(); break;
        case command::editChord: timeline->chords.editSelected(); break;
        case command::deleteChord: timeline->chords.deleteSelection(); break;
        case command::addScaleChangeAtPlayhead: timeline->chords.addScaleChangeAtPlayhead(); break;
        case command::toggleChordLaneArm: timeline->chords.toggleArm(); break;
        case command::collapseChordLane: timeline->chords.toggleCollapsed(); break;
        case command::showChordTrack: timeline->chords.toggleShown(); break;
        case command::writeChordsToTrack: writeChords(session.selectedTrackIdentity(), timeline->chords.chordsToWrite(), {}, true); break;
        case command::lockChordInversion: timeline->chords.toggleLockSelected(); break;
        case command::playChordsViaSelectedTrack:
            if (const auto track = session.selectedTrackIdentity(); track.isValid()) timeline->chords.setPlayVia(track);
            else if (onError) onError("Select an instrument track first.");
            break;
        case command::stopChordPlayback: timeline->chords.setPlayVia({}); break;
        case command::showTransposeTrack: timeline->transposition.toggleShown(); break;
        case command::collapseTransposeLane: timeline->transposition.toggleCollapsed(); break;
        case command::addTranspositionAtPlayhead: timeline->transposition.addAtPlayhead(); break;
        case command::editTransposition: timeline->transposition.editSelected(); break;
        case command::transpositionUp: timeline->transposition.nudge(1); break;
        case command::transpositionDown: timeline->transposition.nudge(-1); break;
        case command::deleteTransposition: timeline->transposition.deleteSelection(); break;
        case command::deleteSelection:
            // D77: selected gain points go before the parts that hold them.
            if (timeline->gainPointsSelected())
            {
                apply(timeline->automationEditor.deleteSelection(session, "Delete gain points"));
                refresh();
                break;
            }
            if (tempoKeysTarget()) { timeline->lane.deleteSelection(); break; }
            if (markerKeysTarget()) { timeline->markers.deleteSelection(); break; }
            if (chordKeysTarget()) { timeline->chords.deleteSelection(); break; }
            if (transposeKeysTarget()) { timeline->transposition.deleteSelection(); break; }
            if (!timeline->partKeyboardTarget) { confirmDeleteTracks(session.selectedTrackIdentities()); break; }
            performPartAction(4, session.activeArrangementPart(), {}, 0); break;
        case command::copy:
            if (chordKeysTarget()) { timeline->chords.copySelection(false); break; }
            if (transposeKeysTarget()) { timeline->transposition.copySelection(false); break; }
            if (hasAutomationSelection()) { automationClipboard(id); break; }
            performPartAction(1, session.activeArrangementPart(), {}, 0); break;
        case command::cutSelection:
            if (chordKeysTarget()) { timeline->chords.copySelection(true); break; }
            if (transposeKeysTarget()) { timeline->transposition.copySelection(true); break; }
            automationClipboard(id); break;
        case command::openPart: performPartAction(2, session.selectedPart(), {}, 0); break;
        case command::duplicate:
            if (chordKeysTarget()) { timeline->chords.duplicateSelection(); break; }
            if (transposeKeysTarget()) { timeline->transposition.duplicateSelection(); break; }
            if (hasAutomationSelection()) { automationClipboard(id); break; }
            performPartAction(3, session.activeArrangementPart(), {}, 0); break;
        case command::paste:
            if (chordKeysTarget()) { timeline->chords.pasteAtPlayhead(); break; }
            if (transposeKeysTarget() && timeline->transposition.canPaste()) { timeline->transposition.pasteAtPlayhead(); break; }
            if (canPasteAutomation()) { automationClipboard(id); break; }
            performPartAction(5, {}, session.selectedTrackIdentity(), session.positionInBeats());
            timeline->partKeyboardTarget = true;
            break;
        case command::pinToTop: togglePinTop(); break;
        case command::hideSelectedTracks: apply(session.setTracksHidden(session.selectedTrackIdentities(), true)); break;
        case command::showAllTracks:
        {
            std::vector<juce::ValueTree> all;
            for (int i = 0; i < session.trackNames().size(); ++i) all.push_back(session.trackIdentity(i));
            apply(session.setTracksHidden(all, false));
            break;
        }
        case command::trackVisibility: showVisibilityMenu(); break;
        case command::showArrangementTrack:
            session.setArrangementTrackShown(!session.arrangementTrackShown());
            if (onChanged) onChanged();
            break;
        case command::addArrangementBlock:
        {
            // A new block follows the last one (bar 1 on an empty lane), four bars long.
            const auto blocks = session.arrangementBlocks();
            const auto at = blocks.empty() ? 0.0 : blocks.back().end;
            int created = 0;
            const auto result = session.addArrangementBlock(at, at + arrangementBlockLength(session, at),
                                                            "Block " + juce::String(session.arrangementBlocks().size() + 1), &created);
            if (result.wasOk()) timeline->blocks.select(created);
            apply(result);
            break;
        }
        case command::toggleArrangementWeld: apply(session.setArrangementWelded(!session.arrangementWelded())); break;
        case command::renameArrangementBlock: timeline->blocks.renameSelected(); break;
        case command::duplicateArrangementBlock: apply(session.duplicateArrangementBlock(selectedArrangementBlock())); break;
        case command::deleteArrangementBlock: apply(session.deleteArrangementBlock(selectedArrangementBlock())); break;
        case command::insertArrangementBlock:
        {
            const auto at = session.positionInBeats();
            apply(session.insertArrangementBlock(at, arrangementBlockLength(session, at),
                                                 "Block " + juce::String(session.arrangementBlocks().size() + 1)));
            break;
        }
        case command::appendBlockToPlaylist:
        {
            auto list = session.playlist();
            list.push_back(selectedArrangementBlock());
            apply(session.setPlaylist(list));
            break;
        }
        case command::clearPlaylist: apply(session.setPlaylist({})); break;
        case command::togglePlaylistPlayback:
            if (session.playlistPlayback()) session.stopPlaylist();
            else apply(session.startPlaylist());
            if (onChanged) onChanged();
            break;
        case command::flattenPlaylist:
        {
            juce::Component::SafePointer<Arrangement> safe(this);
            folderConfirmation = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
                .withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle("Flatten playlist?")
                .withMessage("The song is rewritten in playlist order, with each block's parts repeated as listed, and the "
                             "arrangement blocks are removed. Parts between blocks inside the arranged region are removed and "
                             "later parts follow the new end. Tempo, meter and markers stay. One undo restores everything.")
                .withAssociatedComponent(this).withButton("Cancel", 0).withButton("Flatten", 1),
                [safe](int result)
                {
                    if (!safe || result != 1) return;
                    const auto entries = safe->session.playlist().size();
                    const auto flattened = safe->session.flattenPlaylist();
                    safe->apply(flattened);
                    if (flattened.wasOk() && safe->onReadout)
                        safe->onReadout("Flattened " + juce::String(entries) + " playlist entries into the timeline; the blocks were removed.");
                });
            break;
        }
        case command::recallViewPreset1: case command::recallViewPreset2: case command::recallViewPreset3:
        case command::recallViewPreset4: case command::recallViewPreset5: case command::recallViewPreset6:
        case command::recallViewPreset7: case command::recallViewPreset8: case command::recallViewPreset9:
        case command::recallViewPreset10:
            apply(session.recallViewPreset(id - command::recallViewPreset1 + 1)); break;
        case command::saveViewPreset: showSavePresetMenu(); break;
        case command::newFolder: case command::moveFolderMembership: case command::toggleFolder:
        case command::folderToBus: case command::folderToVisual: case command::unfoldFolder:
        case command::deleteFolder:
            performFolderCommand(id);
            break;
        default: break;
    }
}
std::vector<Arrangement::RowInfo> Arrangement::rowInfo() const
{
    std::vector<RowInfo> result;
    if (timeline == nullptr) return result;
    for (const auto& row : timeline->rows)
        result.push_back({ row.isFolder, row.folderID, row.track, row.depth });
    return result;
}
int Arrangement::rowOfTrackIndex(int track) const
{
    return timeline == nullptr ? -1 : timeline->rowOfTrack(track);
}
int Arrangement::rowTop(int row) const { return timeline == nullptr ? 0 : timeline->top(row); }
int Arrangement::rowHeight(int row) const { return timeline == nullptr ? 0 : timeline->height(row); }
void Arrangement::setPlaylistShown(bool shown) { if (timeline) timeline->blocks.setPlaylistShown(shown); }
juce::Component& Arrangement::timelineView() const { return *timeline; }
int Arrangement::automationRow(const juce::ValueTree& track, const juce::String& key) const
{
    for (int r = 0; r < static_cast<int>(timeline->rows.size()); ++r)
    {
        const auto& row = timeline->rows[static_cast<size_t>(r)];
        if (row.automationLane() && row.automation == key && session.trackIdentity(row.laneOf) == track) return r;
    }
    return -1;
}
bool Arrangement::addLaneRow(int row) const
{
    return juce::isPositiveAndBelow(row, static_cast<int>(timeline->rows.size())) && timeline->rows[static_cast<size_t>(row)].addLane;
}
automationLane::Frame Arrangement::automationFrame(int row) const { return timeline->frameFor(row); }
int Arrangement::automationEdgeAt(juce::Point<float> point) const { return timeline->laneEdgeAt(point); }
AutomationLaneHeader* Arrangement::automationHeader(const juce::ValueTree& track, const juce::String& key) const
{
    const auto it = timeline->automationHeaders.find(Timeline::laneID(track, key));
    return it == timeline->automationHeaders.end() ? nullptr : it->second.get();
}
juce::Button* Arrangement::automationModeChip(const juce::ValueTree& track) const
{
    for (auto& c : timeline->controls) if (c->target == track && c->modeChip.isVisible()) return &c->modeChip;
    return nullptr;
}
juce::Button* Arrangement::automationChip(const juce::ValueTree& track) const
{
    for (auto& c : timeline->controls) if (c->target == track) return &c->automationToggle;
    return nullptr;
}
std::set<size_t> Arrangement::automationSelection(const juce::ValueTree& track, const juce::String& key) const
{
    return timeline->automationEditor.selectionFor(track, key);
}
void Arrangement::showAutomationPicker(const juce::ValueTree& track, juce::Component* anchor, bool region)
{
    if (!track.isValid() || !session.automationTarget(track, "channel/volume")) return;
    if (anchor == nullptr)
        for (auto& c : timeline->controls)
            if (c->target == track && c->isVisible()) anchor = c->automationToggle.isVisible() ? static_cast<juce::Component*>(&c->automationToggle) : c.get();
    const auto touched = session.lastTouchedParameter();
    auto picker = std::make_unique<AutomationPicker>(session.automationTargets(track),
                                                     touched && touched->first == track ? touched->second : juce::String());
    juce::Component::SafePointer<Arrangement> safe(this);
    auto* raw = picker.get();
    raw->onChoose = [safe, track, raw, region](const juce::String& key)
    {
        if (!safe) return;
        if (auto* box = raw->findParentComponentOfClass<juce::CallOutBox>()) box->dismiss();
        safe->openAutomationLane(track, key, region);
    };
    const auto area = anchor != nullptr ? anchor->getScreenBounds() : getScreenBounds().withSizeKeepingCentre(1, 1);
    auto& box = juce::CallOutBox::launchAsynchronously(std::move(picker), area, nullptr);
    box.setLookAndFeel(&getLookAndFeel());
}
void Arrangement::chooseAutomationLaneColour(const juce::ValueTree& track, const juce::String& key)
{
    const auto custom = session.automationLaneColour(track, key);
    chooseColour("Automation", custom.isTransparent() ? session.trackColour(track) : custom, [this, track, key](juce::Colour colour)
    {
        apply(session.setAutomationLaneColour(track, key, colour));
        refresh();
    });
}
void Arrangement::showAutomationLaneMenu(const juce::ValueTree& track, const juce::String& key, juce::Point<int> screen)
{
    timeline->focusLane(track, key);
    const bool hasCurve = session.hasAutomation(track, key);
    juce::PopupMenu menu;
    const auto add = [&](int id, const juce::String& text, bool enabled, bool ticked = false)
    {
        juce::PopupMenu::Item item(text);
        item.itemID = id; item.isEnabled = enabled; item.isTicked = ticked;
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(id);
        menu.addItem(std::move(item));
    };
    add(command::automationSimplify, "Simplify curve", hasCurve);
    add(command::automationResetLane, "Reset lane", true);
    add(command::automationDelete, "Delete automation", hasCurve);
    add(command::automationLaneRead, "Lane read", hasCurve, hasCurve && session.automationLaneRead(track, key));
    add(command::automationLaneRegion, "Region points", true, session.automationLaneRegion(track, key));
    menu.addSeparator();
    int height = session.automationLaneDefault;
    for (const auto& open : session.automationLanes(track)) if (open.key == key) height = open.height;
    juce::PopupMenu heights;
    for (int i = 0; i < static_cast<int>(trackHeight::presets.size()); ++i)
    {
        juce::PopupMenu::Item item(trackHeight::names[static_cast<size_t>(i)]);
        item.itemID = command::trackMicro + i;
        item.isTicked = height == trackHeight::presets[static_cast<size_t>(i)];
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(item.itemID);
        heights.addItem(std::move(item));
    }
    menu.addSubMenu("Height", heights);
    add(command::automationLaneColour, juce::String::fromUTF8("Colour\xe2\x80\xa6"), true);
    add(command::automationResetLaneColour, "Reset colour", !session.automationLaneColour(track, key).isTransparent());
    add(command::automationRandomLaneColours, "Random colours", true);
    menu.addSeparator();
    add(command::automationHideLane, "Hide lane", true);
    menu.setLookAndFeel(&getLookAndFeel());
    juce::Component::SafePointer<Arrangement> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({ screen.x, screen.y, 1, 1 }),
        [safe, track, key](int id)
        {
            if (!safe || id == 0) return;
            safe->timeline->focusLane(track, key);
            if (safe->onCommand) safe->onCommand(id);
        });
}
bool Arrangement::automationKeysTarget() const { return timeline != nullptr && timeline->laneKeyboardTarget; }
bool Arrangement::hasAutomationSelection() const { return automationKeysTarget() && timeline->automationEditor.hasSelection(); }
bool Arrangement::canPasteAutomation() const
{
    return automationKeysTarget() && automationLane::Editor::canPaste() && focusedAutomationLane().has_value();
}
void Arrangement::automationClipboard(int id)
{
    auto& editor = timeline->automationEditor;
    const auto playhead = session.positionInBeats();
    if (id == command::copy) editor.copySelection(session);
    else if (id == command::cutSelection) apply(editor.cutSelection(session));
    else if (id == command::paste) apply(editor.paste(session, focusedAutomationLane(), playhead));
    else if (id == command::duplicate) apply(editor.duplicateSelection(session, session.gridStep(playhead, timeline->scale)));
    refresh();
}
void Arrangement::updateShape() { shapeMenu.update(); }
int Arrangement::gridValue() const { return session.gridValue(std::max(0.0, timeline->beatOfX(viewport.getViewPositionX() + timeline->labelWidth)), timeline->scale); }
void Arrangement::syncGrid()
{
    gridControls::sync(gridBox, gridFeelBox, session.gridSetting(), gridValue());
    timeline->repaint();
}
void Arrangement::openAutomationLane(const juce::ValueTree& track, const juce::String& key, bool region)
{
    auto result = session.addAutomationLane(track, key);
    if (result.wasOk() && region) result = session.setAutomationLaneRegion(track, key, true);
    apply(result);
    timeline->focusLane(track, key);
    refresh();
    if (onChanged) onChanged();
}
std::optional<std::pair<juce::ValueTree, juce::String>> Arrangement::focusedAutomationLane() const
{
    if (timeline == nullptr || !timeline->focusedLaneTrack.isValid()) return {};
    for (const auto& lane : session.automationLanes(timeline->focusedLaneTrack))
        // A Region lane also lives in the roll, shown there while the arrangement hides the track's lanes.
        if (lane.key == timeline->focusedLaneKey && (session.automationLanesShown(timeline->focusedLaneTrack) || lane.region))
            return std::pair { timeline->focusedLaneTrack, timeline->focusedLaneKey };
    return {};
}
void Arrangement::editAutomationPoint(const juce::ValueTree& track, const juce::String& key, size_t index, juce::Point<int> screen,
                                      const juce::ValueTree& part)
{
    const auto points = automationLane::Editor::load(session, track, key, part);
    if (index >= points.size()) return;
    // A Region point's position is typed in project bars, like a Track point's.
    double origin = 0.0;
    for (const auto& p : session.parts()) if (p.identity == part) origin = p.start;
    auto editor = std::make_unique<AutomationPointEditor>(session.automationValueText(track, key, points[index].value),
                                                          session.formatPosition(timecode::Format::bars, points[index].beat + origin));
    juce::Component::SafePointer<Arrangement> safe(this);
    editor->onCommit = [safe, track, key, index, part, origin](const juce::String& valueText, const juce::String& positionText)
    {
        if (!safe) return false;
        const auto value = safe->session.automationValueFromText(track, key, valueText);
        const auto beat = safe->session.parsePosition(timecode::Format::bars, positionText);
        if (!value || !beat)
        {
            if (safe->onError) safe->onError(!value ? "Type a value in the parameter's units, such as " + safe->session.automationValueText(track, key, 0.5) + "."
                                                    : juce::String("Type a position as bar.beat.sixteenth.tick, such as 9.1.1.000."));
            return false;
        }
        safe->apply(safe->timeline->automationEditor.setPoint(safe->session, track, key, index, *beat - origin, *value, part));
        safe->refresh();
        return true;
    };
    auto& box = juce::CallOutBox::launchAsynchronously(std::move(editor), juce::Rectangle<int>(screen.x, screen.y, 1, 1), nullptr);
    box.setLookAndFeel(&getLookAndFeel());
}
int Arrangement::selectedArrangementBlock() const { return timeline == nullptr ? 0 : timeline->blocks.selectedBlock(); }
int Arrangement::rowAt(int y) const { return timeline == nullptr ? -1 : timeline->rowAt(static_cast<float>(y)); }
// D81: the call-out a locked gesture shows, at the pointer.
void Arrangement::showFrozenCallout(juce::Point<int> screen) { showRefusal(screen, ProjectSession::frozenMessage); }
// D81, D82: why a gesture or a command did nothing, at the pointer; the status row repeats it.
void Arrangement::showRefusal(juce::Point<int> screen, const juce::String& message)
{
    auto label = std::make_unique<juce::Label>(juce::String(), message);
    label->setFont(style::font());
    label->setColour(juce::Label::textColourId, palette::text);
    label->setJustificationType(juce::Justification::centred);
    label->setSize(juce::GlyphArrangement::getStringWidthInt(style::font(), message) + 24, 28);
    juce::CallOutBox::launchAsynchronously(std::move(label), juce::Rectangle<int>(screen.x, screen.y, 1, 1), nullptr);
    apply(juce::Result::fail(message));
}
void Arrangement::apply(const juce::Result& result)
{
    if (result.failed()) { if (onError) onError(result.getErrorMessage()); }
    else if (onChanged) onChanged();
}
namespace
{
// D43: the meters offered by the ruler menu. The list stays short on purpose; the map itself accepts
// any numerator 1-64 over 1, 2, 4, 8, 16 or 32, which is what a MIDI import may deliver.
struct MeterChoice { int numerator, denominator; };
constexpr MeterChoice meterChoices[] { {4, 4}, {3, 4}, {2, 4}, {6, 8}, {9, 8}, {12, 8}, {5, 4}, {7, 8}, {5, 8} };
constexpr int meterRemoveID = 100;
}
// D43: the meter menu is the contextual entry to the same session calls the command registry uses.
// The common meters cover what a composer reaches for; any other pair is a MIDI import or, later, the
// dedicated meter lane.
juce::PopupMenu Arrangement::meterMenu(double beat) const
{
    juce::PopupMenu menu;
    const auto bars = session.barsInRange(beat, beat + 1.0e-6);
    const auto barStart = bars.empty() ? 0.0 : bars.front().start;
    const auto barNumber = bars.empty() ? 1 : bars.front().number;
    const auto changes = session.timeSignatures();
    const bool hasChange = std::any_of(changes.begin(), changes.end(), [barStart](const meter::Change& change)
    { return std::abs(change.startBeat - barStart) < 1.0e-6; });
    menu.addSectionHeader("Time signature at bar " + juce::String(barNumber));
    for (size_t i = 0; i < std::size(meterChoices); ++i)
        menu.addItem(static_cast<int>(i) + 1,
                     juce::String(meterChoices[i].numerator) + "/" + juce::String(meterChoices[i].denominator));
    if (hasChange && barStart > 1.0e-9)
    {
        menu.addSeparator();
        menu.addItem(meterRemoveID, "Remove time signature change");
    }
    return menu;
}
void Arrangement::showMeterMenu(double beat, juce::Point<int> screenPosition, bool withMeter)
{
    const auto bars = session.barsInRange(beat, beat + 1.0e-6);
    const auto barStart = bars.empty() ? 0.0 : bars.front().start;
    auto menu = withMeter ? meterMenu(beat) : juce::PopupMenu();
    if (rulerRowsMenu)
    {
        if (withMeter) menu.addSeparator();
        const auto rows = rulerRowsMenu(); // the iterator only references the menu
        for (juce::PopupMenu::MenuItemIterator it(rows); it.next();) menu.addItem(it.getItem());
    }
    juce::Component::SafePointer<Arrangement> safe(this);
    menu.showMenuAsync(
        juce::PopupMenu::Options().withTargetScreenArea({ screenPosition.x, screenPosition.y, 1, 1 }),
        [safe, barStart](int result)
        {
            if (safe == nullptr || result == 0) return;
            // Registry rows carry their command ID, far above the meter choices.
            if (result >= command::palette) { if (safe->onCommand) safe->onCommand(result); return; }
            if (result == meterRemoveID)
            {
                safe->apply(safe->session.removeTimeSignature(barStart));
                return;
            }
            const auto index = static_cast<size_t>(result - 1);
            if (index >= std::size(meterChoices)) return;
            safe->apply(safe->session.setTimeSignature(barStart, meterChoices[index].numerator,
                                                       meterChoices[index].denominator));
        });
}
void Arrangement::showMeterMenuAtPlayhead()
{
    showMeterMenu(session.positionInBeats(), getScreenPosition() + juce::Point<int>(0, 0));
}
juce::Rectangle<float> Arrangement::partBounds(const PartInfo& part) const { return timeline->bounds(part); }
bool Arrangement::audioTrimBandAt(juce::Point<float> at) const { return timeline->partStartAt(at).has_value(); }
bool Arrangement::fadeHandleAt(juce::Point<float> point) const { return timeline->fadeHandleAt(point).has_value(); }
bool Arrangement::fadeShapeAt(juce::Point<float> point) const { return timeline->fadeShapeAt(point).has_value(); }
std::optional<bool> Arrangement::stretchEdgeAt(juce::Point<float> point) const
{
    const auto hit = timeline->stretchEdgeAt(point);
    return hit ? std::optional<bool>(hit->second) : std::nullopt;
}
bool Arrangement::stretchHoverShown() const { return timeline->stretchHover.has_value(); }
std::optional<double> Arrangement::stretchPreview() const
{
    return timeline->stretchDrag && timeline->stretching(timeline->stretchDrag->grabbed) ? std::optional<double>(timeline->stretchDrag->ratio) : std::nullopt;
}
juce::String Arrangement::stretchReadout() const { return timeline->stretchReadout(); }
juce::Rectangle<float> Arrangement::stretchedBounds(const PartInfo& part) const { return timeline->bounds(timeline->stretchedPart(part)); }
bool Arrangement::slipBodyAt(juce::Point<float> point) const { return timeline->slipBodyAt(point).has_value(); }
bool Arrangement::slipHoverShown() const { return timeline->slipHover; }
std::optional<double> Arrangement::slipPreview() const
{
    return timeline->slipDrag && timeline->slipping(timeline->slipDrag->grabbed) ? std::optional<double>(timeline->slipDrag->beats) : std::nullopt;
}
juce::String Arrangement::slipReadout() const { return timeline->slipReadout(); }
std::optional<double> Arrangement::fadeDragPreview() const
{
    return timeline->fadeDrag ? std::optional<double>(timeline->fadeDrag->preview) : std::nullopt;
}
std::optional<juce::Rectangle<float>> Arrangement::fadeShapeChip() const
{
    const auto chip = timeline->shapeChip();
    return chip ? std::optional<juce::Rectangle<float>>(chip->box) : std::nullopt;
}
double Arrangement::crossfadeShown(const juce::ValueTree& identity) const
{
    const auto part = timeline->findPartInfo(identity);
    const auto layout = part ? timeline->fadeLayout(*part, timeline->bounds(*part)) : std::nullopt;
    return layout && layout->crossfadeOn() ? layout->overlapIn : 0.0;
}
juce::ValueTree Arrangement::trimmingAudioPart() const { return timeline->trimmingPart; }
double Arrangement::audioTrimPreview() const { return timeline->trimPreview; }
juce::String Arrangement::audioTrimReadout() const { return timeline->trimReadout; }
Arrangement::AudioDropState Arrangement::audioDropState() const
{
    const auto& d = timeline->audioDrop;
    return { d.active, d.track, d.items.size(), d.beat, d.refusal };
}
juce::FileDragAndDropTarget& Arrangement::fileDropTarget() { return *timeline; }
double Arrangement::timelineScale() const { return timeline->scale; }
float Arrangement::timelineX(double beat) const { return timeline->xOfBeat(beat); }
bool Arrangement::audioThumbnailsReady() const
{
    // An empty thumbnail counts as loaded until Tracktion has opened its file, so that has to have happened too.
    for (const auto& [path, thumb] : timeline->thumbnails)
        if (auto* smart = dynamic_cast<const tracktion::SmartThumbnail*>(thumb.get());
            !thumb->isFullyLoaded() || (smart != nullptr && smart->isOutOfDate() && juce::File(path).existsAsFile())) return false;
    return true;
}
void Arrangement::updatePendingImport()
{
    timeline->layoutPendingImport();
    timeline->repaint();
}
juce::Rectangle<int> Arrangement::importAnchor() const
{
    if (timeline->pendingAnchor.isEmpty()) return {};
    return timeline->localAreaToGlobal(timeline->pendingAnchor.toNearestInt());
}
// D66: Takes (board "D66 · Comp gesture, menus and states"); the take's index is in the action. D76: an audio part's
// takes have no Edit take (they are edited on their lanes) and a linked part adds Unlink takes.
void Arrangement::addTakesMenu(juce::PopupMenu& menu, const juce::ValueTree& identity) const
{
    const int takes = session.partTakeCount(identity);
    if (takes < 2) return;
    const bool audio = session.isAudioTakePart(identity);
    menu.addSeparator();
    juce::PopupMenu sub;
    const auto withKey = [&](juce::PopupMenu& into, int action, const juce::String& label, int command, bool ticked = false, bool danger = false)
    {
        juce::PopupMenu::Item item(label);
        item.itemID = action;
        item.isTicked = ticked;
        item.isEnabled = !session.isRecording();
        if (danger) item.colour = palette::danger;
        if (commandShortcut && command != 0) item.shortcutKeyDescription = commandShortcut(command);
        into.addItem(std::move(item));
    };
    int trackIndex = 0;
    for (const auto& p : session.parts()) if (p.identity == identity) trackIndex = p.track;
    const auto track = session.trackIdentity(trackIndex);
    withKey(sub, takeActionLanes, "Show take lanes", command::takeLanes, session.takeLanesShown(track));
    sub.addSeparator();
    juce::PopupMenu whole, edit, copy, remove;
    for (int take = 0; take < takes; ++take)
    {
        const auto name = session.takeLaneName(track, take);
        withKey(whole, takeActionWhole + take, name, 0);
        withKey(edit, takeActionEdit + take, name, 0);
        withKey(copy, takeActionCopy + take, name, 0);
        withKey(remove, takeActionDelete + take, name, 0, false, true);
    }
    sub.addSubMenu("Use whole take", whole, !session.isRecording());
    if (!audio) sub.addSubMenu("Edit take", edit, !session.isRecording());
    sub.addSubMenu("Take to new track", copy, !session.isRecording());
    sub.addSubMenu("Delete take", remove, !session.isRecording());
    sub.addSeparator();
    withKey(sub, takeActionFlatten, "Flatten comp", command::takeFlatten);
    if (session.takeGroupSize(identity) > 0) withKey(sub, takeActionUnlink, "Unlink takes", command::takeUnlink);
    menu.addSubMenu("Takes", sub);
}
juce::PopupMenu Arrangement::partMenu(const juce::ValueTree& identity) const
{
    juce::PopupMenu menu;
    const auto addAction = [&](int action, const juce::String& label, bool enabled = true)
    {
        juce::PopupMenu::Item item(label);
        item.itemID = action;
        item.isEnabled = enabled;
        const int ids[] { 0, command::copy, command::openPart, command::duplicate, command::deleteSelection,
                          command::paste, command::renamePart, command::splitChordIntoTracks,
                          command::quantisePitchToScale, command::midiQuantize, command::midiHumanize,
                          command::midiTranspose, command::midiNoteOperator, command::midiStrum };
        item.shortcutKeyDescription = commandShortcut ? commandShortcut(ids[action]) : partShortcut(action).getTextDescriptionWithIcons();
        if (action == 4 && !commandShortcut)
            item.shortcutKeyDescription += " / " + juce::KeyPress(juce::KeyPress::deleteKey).getTextDescriptionWithIcons();
        menu.addItem(std::move(item));
    };
    // D106: Mute Part, ticked while the part is muted, under its registry id with its live binding.
    const auto addMuteItem = [&]
    {
        juce::PopupMenu::Item item("Mute Part");
        item.itemID = command::mutePart;
        item.isTicked = session.partMuted(identity);
        item.isEnabled = !commandEnabled || commandEnabled(command::mutePart);
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(command::mutePart);
        menu.addItem(std::move(item));
    };
    // D79: Split at Playhead and Glue Parts under their registry ids, with live bindings and availability.
    const auto addSplitGlue = [&]
    {
        menu.addSeparator();
        for (const auto& [id, label] : { std::pair { int(command::splitAtPlayhead), "Split at Playhead" }, std::pair { int(command::glueParts), "Glue Parts" } })
        {
            juce::PopupMenu::Item item(label);
            item.itemID = id;
            item.isEnabled = !commandEnabled || commandEnabled(id);
            // Without the registry (a bare arrangement), the default keys: Cmd+T and Cmd+J.
            item.shortcutKeyDescription = commandShortcut ? commandShortcut(id)
                : juce::KeyPress(id == command::glueParts ? 'J' : 'T', juce::ModifierKeys::commandModifier, 0).getTextDescriptionWithIcons();
            menu.addItem(std::move(item));
        }
        menu.addSeparator();
        // D82: Bounce in Place… and Bounce in Place Again, a group of their own.
        for (const auto& [id, label] : { std::pair { int(command::bounceInPlace), juce::String::fromUTF8("Bounce in Place\xe2\x80\xa6") },
                                         std::pair { int(command::bounceAgain), juce::String("Bounce in Place Again") } })
        {
            juce::PopupMenu::Item item(label);
            item.itemID = id;
            item.isEnabled = !commandEnabled || commandEnabled(id);
            // Without the registry (a bare arrangement), the default key: Ctrl+B.
            if (commandShortcut) item.shortcutKeyDescription = commandShortcut(id);
            else if (id == command::bounceInPlace) item.shortcutKeyDescription = juce::KeyPress('B', juce::ModifierKeys::ctrlModifier, 0).getTextDescriptionWithIcons();
            menu.addItem(std::move(item));
        }
        menu.addSeparator();
    };
    if (identity.isValid() && session.isAudioPart(identity))
    {
        // D05: an audio part has the arrangement's part actions only; no editor and no MIDI functions.
        addAction(1, "Copy");
        addAction(6, "Rename Part...");
        addAction(3, "Duplicate");
        addTakesMenu(menu, identity); // D76
        menu.addSeparator();
        addMuteItem();
        addSplitGlue();
        addAction(4, "Delete");
        menu.addSeparator();
        // D70: the fade commands under their registry ids, with their live bindings and availability.
        const auto addCommand = [&](juce::PopupMenu& into, int id, const juce::String& label, bool ticked = false)
        {
            juce::PopupMenu::Item item(label);
            item.itemID = id;
            item.isTicked = ticked;
            item.isEnabled = !commandEnabled || commandEnabled(id);
            if (commandShortcut) item.shortcutKeyDescription = commandShortcut(id);
            into.addItem(std::move(item));
        };
        // D87 board 4: one scanned ARA plugin names the row; several open a submenu, the part's own ticked.
        {
            const auto plugins = session.araPlugins();
            const auto parts = session.selectedArrangementParts();
            if (plugins.size() <= 1)
                addCommand(menu, command::araEdit, plugins.empty() ? juce::String("Edit with ARA Plugin") : "Edit with " + plugins.front().name);
            else
            {
                juce::PopupMenu sub;
                const auto own = session.audioPart(identity);
                for (size_t i = 0; i < plugins.size(); ++i)
                {
                    juce::PopupMenu::Item item(plugins[i].name);
                    item.itemID = araPluginAction + static_cast<int>(i);
                    item.isTicked = own && own->araPlugin == plugins[i].name && own->araProblem.isEmpty();
                    item.isEnabled = session.canEditWithAra(parts, plugins[i].id);
                    sub.addItem(std::move(item));
                }
                menu.addSubMenu("Edit with ARA Plugin", sub, !commandEnabled || commandEnabled(command::araEdit));
            }
            addCommand(menu, command::araRender, "Render ARA to Audio");
            addCommand(menu, command::araRemove, "Remove ARA");
            // D88 for an ARA plugin, which lives in no slot: the part stands for it.
            if (const auto own = session.audioPart(identity); own && own->araPlugin.isNotEmpty())
            {
                if (own->araProblem == "is quarantined") addCommand(menu, command::pluginReleaseQuarantined, "Release plugin from quarantine");
                else if (own->araProblem.isEmpty()) addCommand(menu, command::pluginQuarantine, "Quarantine plugin");
            }
            menu.addSeparator();
        }
        addCommand(menu, command::fadeInToPlayhead, "Fade In to Playhead");
        addCommand(menu, command::fadeOutFromPlayhead, "Fade Out from Playhead");
        addCommand(menu, command::crossfadeSelectedParts, "Crossfade Selected Parts");
        addCommand(menu, command::removeFades, "Remove Fades");
        menu.addSeparator();
        using Edge = ProjectSession::FadeEdge;
        using Shape = tracktion::AudioFadeCurve::Type;
        const auto selection = session.selectedArrangementParts();
        const auto shapes = [&](Edge edge, std::initializer_list<std::tuple<int, Shape, const char*>> rows)
        {
            juce::PopupMenu sub;
            const auto shared = session.audioFadeShape(selection, edge);
            for (const auto& [id, shape, name] : rows) addCommand(sub, id, name, shared == shape);
            return sub;
        };
        menu.addSubMenu("Fade In Shape", shapes(Edge::in, { { command::fadeInLinear, Shape::linear, "Linear" }, { command::fadeInConvex, Shape::convex, "Convex" },
                                                             { command::fadeInConcave, Shape::concave, "Concave" }, { command::fadeInSCurve, Shape::sCurve, "S-curve" } }),
                        session.hasAudioFade(selection, Edge::in));
        menu.addSubMenu("Fade Out Shape", shapes(Edge::out, { { command::fadeOutLinear, Shape::linear, "Linear" }, { command::fadeOutConvex, Shape::convex, "Convex" },
                                                               { command::fadeOutConcave, Shape::concave, "Concave" }, { command::fadeOutSCurve, Shape::sCurve, "S-curve" } }),
                        session.hasAudioFade(selection, Edge::out));
        menu.addSubMenu("Crossfade Shape", shapes(Edge::crossfade, { { command::crossfadeEqualPower, Shape::convex, "Equal Power" },
                                                                     { command::crossfadeEqualGain, Shape::linear, "Equal Gain" } }),
                        session.hasAudioFade(selection, Edge::crossfade));
        menu.addSeparator();
        addCommand(menu, command::resetStretch, "Reset Stretch"); // D71
        menu.addSubMenu("Stretch Mode", stretchModeMenu(), !commandEnabled || commandEnabled(command::stretchModeAuto)); // D75
        // D73 board 4: quantise in the audio editor.
        addCommand(menu, command::quantizeAudio, juce::String::fromUTF8("Quantize Audio…"));
        addCommand(menu, command::resetWarp, "Reset Warp");
        addCommand(menu, command::setGuidePart, "Guide Part", selectionIsGuide && selectionIsGuide()); // D73: ticked while every selected part guides
        menu.addSeparator();
        // D72 board 4: reverse, normalise, part gain and strip silence in their own group.
        addCommand(menu, command::reverseAudio, "Reverse");
        addCommand(menu, command::normaliseAudio, juce::String::fromUTF8("Normalise…"));
        addCommand(menu, command::resetPartGain, "Reset Part Gain");
        addCommand(menu, command::partGain, juce::String::fromUTF8("Part Gain…")); // D77
        addCommand(menu, command::resetGainCurve, "Reset Gain Curve");
        addCommand(menu, command::stripSilence, juce::String::fromUTF8("Strip Silence…"));
        menu.addSeparator();
    }
    else if (identity.isValid())
    {
        addAction(1, "Copy");
        addAction(2, "Open in Piano Roll");
        addAction(6, "Rename Part...");
        addAction(3, "Duplicate");
        addMuteItem();
        addSplitGlue();
        addAction(7, juce::String::fromUTF8("Split chord into tracks…"),
                  !session.isRecording() && (!commandEnabled || commandEnabled(command::splitChordIntoTracks))); // D68
        addAction(8, "Quantise pitch to scale", !session.isRecording()); // D69
        // D102: the drawer's functions with its current values, on the part selection.
        menu.addSeparator();
        addAction(9, "Quantize", !session.isRecording());
        addAction(10, "Humanize", !session.isRecording());
        addAction(11, "Transpose", !session.isRecording());
        addAction(12, "Note operator", !session.isRecording());
        addAction(13, "Strum", !session.isRecording());
        addTakesMenu(menu, identity);
        menu.addSeparator();
        addAction(4, "Delete");
        menu.addSeparator();
    }
    addAction(5, "Paste", session.canPastePart());
    return menu;
}
juce::PopupMenu Arrangement::stretchModeMenu() const
{
    // D75 board 1: the selected plain parts' own mode is ticked (Auto when they have none); Auto names what it
    // resolves to; a selection whose parts differ ticks nothing.
    std::set<juce::String> own, follows;
    for (const auto& part : session.selectedArrangementParts())
        if (session.isAudioPart(part) && !session.isAraPart(part))
        {
            const auto mode = session.partStretchMode(part);
            own.insert(mode ? stretch::idOf(*mode) : juce::String());
            follows.insert(stretch::nameOf(session.effectiveTrackStretchMode(part.getParent())));
        }
    const auto shared = own.size() == 1 ? std::optional(*own.begin()) : std::nullopt;
    juce::PopupMenu modes;
    const auto row = [&](int id, const juce::String& label, bool ticked)
    {
        juce::PopupMenu::Item item(label);
        item.itemID = id;
        item.isTicked = ticked;
        item.isEnabled = !commandEnabled || commandEnabled(id);
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(id);
        modes.addItem(std::move(item));
    };
    row(command::stretchModeAuto, follows.size() == 1 ? "Auto (Track: " + *follows.begin() + ")" : juce::String("Auto (each track)"), shared && shared->isEmpty());
    modes.addSeparator();
    for (const auto mode : stretch::modes)
        row(command::stretchModePolyphonic + static_cast<int>(mode), stretch::nameOf(mode), shared && *shared == stretch::idOf(mode));
    return modes;
}
void Arrangement::showPartMenu(const juce::ValueTree& identity, const juce::ValueTree& track,
                               double start, juce::Point<int> position)
{
    timeline->cancel();
    if (identity.isValid())
    {
        if (!session.setActivePart(identity) && !session.selectPart(identity)) return;
        if (onChanged) onChanged();
    }
    auto menu = partMenu(identity);
    menu.setLookAndFeel(&getLookAndFeel());
    juce::Component::SafePointer<Arrangement> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({position.x, position.y, 1, 1}),
        [safe, identity, track, start](int result)
        {
            if (safe && result != 0) safe->performPartAction(result, identity, track, start);
        });
}
void Arrangement::performPartAction(int action, const juce::ValueTree& identity, const juce::ValueTree& track, double start)
{
    // Use captured identities, not a selection which may have changed while the menu was open.
    if (action == 1) apply(session.copyPart(identity));
    if (action == 2)
    {
        if (!session.setActivePart(identity) && !session.selectPart(identity)) { if (onError) onError("Part no longer exists."); return; }
        if (onChanged) onChanged();
        if (onOpenEditor) onOpenEditor();
    }
    if (action == 3) apply(session.duplicatePart(identity));
    // D46: deleting a part of a multi-selection deletes the whole selection in one undo step.
    if (action == 4)
        apply(session.isPartSelected(identity) && session.selectedArrangementParts().size() > 1 ? session.deleteParts(session.selectedArrangementParts())
                                                                                   : session.deletePart(identity));
    if (action == 6) renamePart(identity);
    if (action == 7 && onCommand) onCommand(command::splitChordIntoTracks); // D68: the selection showPartMenu made
    if (action == 8 && onCommand) onCommand(command::quantisePitchToScale); // D69
    // The audio part menu's registry rows: D70 fades, D71 Reset Stretch, D72 Reverse … Strip Silence (contiguous ids).
    if (action >= command::fadeInToPlayhead && action <= command::setGuidePart && onCommand) { onCommand(action); return; }
    if (action >= command::stretchModeAuto && action <= command::stretchModeTape && onCommand) { onCommand(action); return; } // D75
    if (action >= command::partGain && action <= command::resetGainCurve && onCommand) { onCommand(action); return; } // D77
    if ((action == command::pluginQuarantine || action == command::pluginReleaseQuarantined) && onCommand) { onCommand(action); return; }
    if ((action == command::splitAtPlayhead || action == command::glueParts) && onCommand) { onCommand(action); return; } // D79
    if ((action == command::bounceInPlace || action == command::bounceAgain) && onCommand) { onCommand(action); return; } // D82
    if (action >= araPluginAction && action < araPluginAction + 256) // D87: the submenu's plugin rows
    {
        const auto plugins = session.araPlugins();
        if (const auto index = static_cast<size_t>(action - araPluginAction); index < plugins.size() && onEditWithAra) onEditWithAra(plugins[index].id);
        return;
    }
    if (action >= 9 && action <= 13 && onCommand) // D102
        onCommand(action == 9 ? command::midiQuantize : action == 10 ? command::midiHumanize
                  : action == 11 ? command::midiTranspose : action == 12 ? command::midiNoteOperator : command::midiStrum);
    // D66: the part menu's Takes entries act on that part alone.
    if (action == takeActionLanes) { session.setTakeLanesShown(track, !session.takeLanesShown(track)); refresh(); }
    if (action == takeActionFlatten) apply(session.flattenComp({ identity }));
    if (action == takeActionUnlink) apply(session.unlinkTakes({ identity })); // D76
    if (action >= takeActionWhole && action < takeActionWhole + 100) apply(session.useWholeTake({ identity }, action - takeActionWhole));
    if (action >= takeActionCopy && action < takeActionCopy + 100) apply(session.takeToNewTrack({ identity }, action - takeActionCopy));
    if (action >= takeActionDelete && action < takeActionDelete + 100) apply(session.deleteTake({ identity }, action - takeActionDelete));
    if (action >= takeActionEdit && action < takeActionEdit + 100) { editTake(identity, action - takeActionEdit); return; }
    if (action >= takeActionLanes) { refresh(); if (onChanged) onChanged(); }
    if (action == 5)
    {
        int index = 0;
        while (index < session.trackNames().size() && session.trackIdentity(index) != track) ++index;
        apply(session.pastePart(index, start));
    }
}
juce::PopupMenu Arrangement::heightMenu(const juce::ValueTree& identity) const
{
    juce::PopupMenu menu;
    const int height = session.trackHeight(identity);
    for (int i = 0; i < static_cast<int>(trackHeight::presets.size()); ++i)
    {
        juce::PopupMenu::Item item(trackHeight::names[i]);
        item.itemID = command::trackMicro + i;
        item.isEnabled = identity.isValid();
        item.isTicked = height == trackHeight::presets[i];
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(item.itemID);
        menu.addItem(std::move(item));
    }
    return menu;
}
void Arrangement::applyHeightCommand(int id, const juce::ValueTree& target)
{
    const int height = session.trackHeight(target);
    const int value = id >= command::trackMicro && id <= command::trackJumbo
        ? trackHeight::presets[id - command::trackMicro]
        : std::clamp(height + (id == command::trackHeightIncrease ? trackHeight::step : -trackHeight::step),
                     trackHeight::minimum, trackHeight::maximum);
    apply(session.setTrackHeight(target, value));
}
juce::PopupMenu Arrangement::trackMenu(const juce::ValueTree& identity) const
{
    // UI10 Fix 6: the one menu for a track (header or mixer strip), in sections; the header has no
    // overflow button. Every entry is a registry command with its live shortcut; on/off entries tick.
    juce::PopupMenu menu;
    const bool single = session.selectedTrackIdentities().size() == 1 && identity.isValid();
    const bool several = session.selectedTrackIdentities().size() > 1;
    const auto role = session.role(identity);
    const bool master = role == ProjectSession::TrackRole::master;
    const bool hybrid = role == ProjectSession::TrackRole::hybrid;
    // D100: MIDI-only and audio-only entries appear on their own kind only.
    const bool midiTrack = trackKind::isMidi(identity), audioTrack = trackKind::isAudio(identity);
    const bool recording = session.isRecording();
    const auto add = [&](int id, const juce::String& label, bool enabled, bool ticked = false, juce::Colour colour = {})
    {
        juce::PopupMenu::Item item(label);
        item.itemID = id;
        item.isEnabled = enabled;
        item.isTicked = ticked;
        if (!colour.isTransparent()) item.colour = colour;
        // Rename and Delete carry the registry's shortcuts under their local menu ids.
        const int bound = id == 1 ? command::renameTrack : id == 2 ? command::deleteSelection : id;
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(bound);
        menu.addItem(std::move(item));
    };

    menu.addSectionHeader(identity.isValid() ? session.trackName(identity) : juce::String("Track"));
    add(1, "Rename Track", single && !master);
    menu.addSubMenu("Track Height", heightMenu(identity));
    add(command::chooseTrackColour, "Track Colour...", single);
    add(command::resetTrackColour, "Reset Track Colour", single);
    add(command::randomTrackColours, several ? "Random Track Colours" : "Random Track Colour", identity.isValid());
    if (!identity.isValid()) return menu;

    menu.addSectionHeader("Play and Record");
    add(command::trackMute, "Mute", true, session.trackMuted(identity));
    // D81: on tracks that hold parts.
    if (hybrid)
    {
        const bool frozen = session.trackFrozen(identity);
        add(command::toggleFreeze, frozen ? (several ? "Unfreeze Tracks" : "Unfreeze Track") : (several ? "Freeze Tracks" : "Freeze Track"),
            !recording && (frozen || session.freezeRefusal(identity).isEmpty()), frozen);
        // D82: the selected tracks' parts, whole.
        const bool bounceable = !recording && session.trackHasParts(identity);
        add(command::bounceInPlace, juce::String::fromUTF8("Bounce in Place\xe2\x80\xa6"), bounceable);
        add(command::bounceAgain, "Bounce in Place Again", bounceable && (!commandEnabled || commandEnabled(command::bounceAgain)));
    }
    // D83: on every channel but the master; the clicked track, or every selected one when it is among them.
    if (!master)
    {
        const bool off = session.disabledOwn(identity);
        add(command::toggleTrackEnabled, off ? (several ? "Enable Tracks" : "Enable Track") : (several ? "Disable Tracks" : "Disable Track"),
            session.disableRefusal(identity).isEmpty(), false);
    }
    if (master) add(command::masterMono, "MONO Listening", true, session.masterMono());
    else add(command::trackSolo, "Solo", true, session.trackSoloed(identity));
    if (hybrid)
    {
        add(command::trackArm, "Record Enable", !recording, session.recordArmed(identity));
        if (midiTrack) add(command::monitor, "MIDI Monitoring", !recording, session.monitoring(identity));
        else add(command::trackAudioMonitor, "Audio Monitoring", !recording, session.audioMonitoring(identity));
    }
    if (midiTrack || trackKind::isAudio(identity))
    {
        // D66: the track's record mode (Global follows the transport's) and its take lanes (D76: audio tracks too).
        juce::PopupMenu modes;
        const auto own = session.trackRecordMode(identity);
        for (const auto& [id, mode, label] : { std::tuple { command::trackRecordModeGlobal, std::optional<takes::Mode>(), "Global (" + takes::name(session.recordMode()) + ")" },
                                               std::tuple { command::trackRecordModeMerge, std::optional(takes::Mode::merge), juce::String("Merge") },
                                               std::tuple { command::trackRecordModeReplace, std::optional(takes::Mode::replace), juce::String("Replace") },
                                               std::tuple { command::trackRecordModeNewTake, std::optional(takes::Mode::newTake), juce::String("New take") } })
        {
            juce::PopupMenu::Item item(label);
            item.itemID = id;
            item.isTicked = own == mode;
            item.isEnabled = single && !recording;
            if (mode == takes::Mode::replace) item.colour = palette::danger;
            if (commandShortcut) item.shortcutKeyDescription = commandShortcut(id);
            modes.addItem(std::move(item));
            if (id == command::trackRecordModeGlobal) modes.addSeparator();
        }
        menu.addSubMenu("Record Mode: " + (own ? takes::name(*own) : juce::String("Global")), modes, !recording);
        // D78 board 4: ticked = follows the Transpose lane; unticked plays as written.
        add(command::toggleFollowTransposition, "Follow Global Transposition", !recording, session.ownFollowsTransposition(identity));
        // Always listed, so the take lanes are found before a track has two takes.
        const int takes = session.trackTakeCount(identity);
        add(command::takeLanes, takes >= 2 ? "Show Take Lanes (" + juce::String(takes) + ")" : juce::String("Show Take Lanes"),
            takes >= 2, session.takeLanesShown(identity));
        add(command::takeNew, "New Take", single && !recording && !session.partsWithTake(identity, -1).empty());
    }

    // D05: audio files onto this track at the playhead (the command imports onto the selected track).
    if (hybrid) add(command::importAudio, juce::String::fromUTF8("Import Audio…"), single && !recording);
    if (hybrid)
    {
        // D75 board 2: the stretch mode the track's audio parts in Auto play with; Auto names the project's.
        juce::PopupMenu modes;
        const auto own = session.trackStretchMode(identity);
        const auto row = [&](int id, const juce::String& label, bool ticked)
        {
            juce::PopupMenu::Item item(label);
            item.itemID = id;
            item.isTicked = ticked;
            item.isEnabled = !recording;
            if (commandShortcut) item.shortcutKeyDescription = commandShortcut(id);
            modes.addItem(std::move(item));
        };
        row(command::trackStretchModeAuto, "Auto (Project: " + stretch::nameOf(session.projectStretchMode()) + ")", !own);
        modes.addSeparator();
        for (const auto mode : stretch::modes) row(command::trackStretchModePolyphonic + static_cast<int>(mode), stretch::nameOf(mode), own == mode);
        menu.addSubMenu("Default Stretch Mode", modes, !recording);
    }
    if (midiTrack)
    {
        menu.addSectionHeader("Input");
        add(command::trackInput, "MIDI Input...", !recording);
    }
    else if (audioTrack)
    {
        menu.addSectionHeader("Input");
        add(command::trackAudioInput, "Audio Input: " + session.audioInputName(identity) + "...", !recording);
        add(command::audioInputGroups, "Configure Audio Input Groups...", !recording);
    }

    menu.addSectionHeader("Routing");
    // The master ends the mix: no sends, no instrument and no folders, only inserts and output.
    if (master)
    {
        add(command::trackEffect, "Master Audio Effects...", true);
        add(command::trackOutput, "Audio Output: " + session.audioOutputName(identity) + "...", true);
    }
    else
    {
        if (midiTrack) add(command::instruments, "Plugin: " + session.instrumentName(identity) + "...", true);
        add(command::trackEffect, "Audio Effects...", true);
        add(command::trackSends, "Sends...", trackRole::acceptsSends(role) && !recording);
        add(command::trackBusOutput, "Output: " + session.audioOutputName(identity) + "...", true);
        if (hybrid) add(command::trackOutput, "Audio Interface Output...", true);
        // D93: the Tracks-menu actions on the clicked selection, one undo step each.
        add(command::routeSelectionToNewBus, several ? "Route Selected to New Bus" : "Route to New Bus", !recording);
        add(command::sendSelectionToNewFx, several ? "Send Selected to New FX Track" : "Send to New FX Track",
            trackRole::acceptsSends(role) && !recording);
    }

    if (midiTrack)
    {
        menu.addSectionHeader("Editing");
        add(command::inlineEditing, "Inline Note Editing", true, session.inlineEditing(identity));
        add(command::inlineVelocityLane, "Inline Velocity Lane", session.inlineEditing(identity), session.inlineVelocityLane(identity));
    }

    // Deleting the master is never offered: it is the document's fixed output stage.
    if (master) return menu;
    menu.addSectionHeader("Organise");
    add(command::saveTrackPreset, juce::String::fromUTF8("Save Track as Preset…"), single);
    add(command::hideSelectedTracks, several ? "Hide Selected Tracks" : "Hide Track", true);
    add(command::pinToTop, session.pinnedTop(identity) ? "Unpin from Top" : "Pin to Top",
        !trackRole::isPinned(role) && session.trackFolder(identity).isEmpty());
    add(command::newFolder, "Group in New Folder", !trackRole::isPinned(role));
    add(command::moveFolderMembership, "Move to Folder...", !trackRole::isPinned(role));
    menu.addSeparator();
    add(2, several ? "Delete Selected Tracks" : "Delete Track", true, false, palette::danger);
    return menu;
}
void Arrangement::showTrackMenu(const juce::ValueTree& identity, juce::Point<int> position)
{
    timeline->cancel();
    auto targets = session.selectedTrackIdentities();
    if (std::find(targets.begin(), targets.end(), identity) == targets.end())
    {
        for (int i = 0; i < session.trackNames().size(); ++i)
            if (session.trackIdentity(i) == identity) { session.selectTrack(i); break; }
        targets = {identity};
        if (onChanged) onChanged();
    }
    auto menu = trackMenu(identity);
    menu.setLookAndFeel(&getLookAndFeel());
    juce::Component::SafePointer<Arrangement> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({position.x, position.y, 1, 1}),
        [safe, identity, targets](int result)
        {
            if (!safe) return;
            if (result == 1 && targets.size() == 1) safe->renameTrack(identity);
            if (result == 2) safe->confirmDeleteTracks(targets);
            if (result == command::chooseTrackColour && targets.size() == 1) safe->chooseTrackColour(identity);
            if (result == command::resetTrackColour && targets.size() == 1)
                safe->apply(safe->session.resetTrackColour(identity));
            if (result == command::randomTrackColours) safe->apply(safe->session.randomiseTrackColours(targets));
            if (result >= command::trackMicro && result <= command::trackJumbo)
                safe->applyHeightCommand(result, identity);
            // Every other entry is a registry command on the clicked track.
            const bool local = result <= 2 || result == command::chooseTrackColour || result == command::resetTrackColour
                            || result == command::randomTrackColours || (result >= command::trackMicro && result <= command::trackJumbo);
            if (!local && safe->onTrackCommand) safe->onTrackCommand(result, identity);
        });
}
void Arrangement::confirmDeleteTracks(const std::vector<juce::ValueTree>& targets)
{
    if (targets.empty()) return;
    // The master is never a delete target: selection, Delete and the context menu all skip it.
    std::vector<juce::ValueTree> deletable;
    for (const auto& identity : targets)
        if (session.role(identity) != ProjectSession::TrackRole::master) deletable.push_back(identity);
    if (deletable.empty()) return;
    // Ignore repeated Delete while the captured batch is awaiting confirmation.
    if (awaitingTrackDeletion) return;
    const bool populated = std::any_of(deletable.begin(), deletable.end(),
        [this](const auto& identity) { return session.trackHasParts(identity); });
    if (!populated)
    {
        const auto result = session.deleteTracks(deletable);
        if (result.wasOk()) { if (onChanged) onChanged(); }
        else confirmDisconnectAndDelete(deletable, result.getErrorMessage());
        return;
    }
    juce::StringArray names;
    for (const auto& identity : deletable) names.add(session.trackName(identity));
    const bool multiple = deletable.size() > 1;
    juce::Component::SafePointer<Arrangement> safe(this);
    awaitingTrackDeletion = true;
    deleteConfirmation = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
        .withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle(multiple ? "Delete tracks?" : "Delete track?")
        .withMessage("Delete " + names.joinIntoString(", ") + " and all their parts? This can be undone.")
        .withAssociatedComponent(this).withButton("Cancel", 0).withButton(multiple ? "Delete tracks" : "Delete track", 1),
        [safe, deletable](int result)
        {
            if (!safe) return;
            safe->awaitingTrackDeletion = false;
            if (result != 1) return;
            const auto deleted = safe->session.deleteTracks(deletable);
            if (deleted.wasOk()) { if (safe->onChanged) safe->onChanged(); }
            else safe->confirmDisconnectAndDelete(deletable, deleted.getErrorMessage());
        });
}
void Arrangement::confirmDisconnectAndDelete(const std::vector<juce::ValueTree>& targets, juce::String message)
{
    // Incoming routes are never cut silently: the user confirms the explicit disconnect.
    if (awaitingTrackDeletion) return;
    awaitingTrackDeletion = true;
    juce::Component::SafePointer<Arrangement> safe(this);
    deleteConfirmation = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
        .withIconType(juce::MessageBoxIconType::WarningIcon).withTitle("Disconnect and delete?")
        .withMessage(message + "\n\nDisconnect those routes and delete the channel? This can be undone.")
        .withAssociatedComponent(this).withButton("Cancel", 0).withButton("Disconnect and delete", 1),
        [safe, targets](int result)
        {
            if (!safe) return;
            safe->awaitingTrackDeletion = false;
            if (result == 1) safe->apply(safe->session.deleteTracks(targets, true));
        });
}
void Arrangement::renameFolder(const juce::String& id)
{
    if (session.folder(id).id.isEmpty()) return;
    session.selectFolder(id);
    timeline->beginFolderRename(id);
}
juce::PopupMenu Arrangement::folderMenu(const juce::String& id) const
{
    juce::PopupMenu menu;
    const auto info = session.folder(id);
    if (info.id.isEmpty()) return menu;
    const auto add = [&](int commandID, juce::String label, bool enabled = true, bool ticked = false)
    {
        juce::PopupMenu::Item item(label);
        item.itemID = commandID;
        item.isEnabled = enabled;
        item.isTicked = ticked;
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(commandID);
        menu.addItem(std::move(item));
    };
    menu.addSectionHeader(info.name + (info.hasBus() ? " — bus folder" : " — visual folder"));
    menu.addItem(1, "Rename Folder...");
    menu.addItem(2, "Move Selected Tracks Into This Folder", !session.selectedTrackIdentities().empty());
    // Colours are chosen with the shared picker, never from a fixed list.
    menu.addItem(3, "Folder Colour...");
    menu.addItem(4, "Reset Folder Colour", info.colour.getAlpha() > 0);
    menu.addSeparator();
    add(command::toggleFolder, session.folderCollapsed(id) ? "Expand Folder" : "Collapse Folder");
    add(command::pinToTop, session.folderPinnedTop(id) ? "Unpin Folder from Top" : "Pin Folder to Top", info.parent.isEmpty());
    add(command::moveFolderMembership, "Move Selected Tracks Into This Folder");
    add(command::folderToBus, "Convert to Bus Folder", !info.hasBus());
    add(command::folderToVisual, "Convert to Visual Folder", info.hasBus());
    add(command::saveTrackPreset, juce::String::fromUTF8("Save Folder as Preset…"));
    // D78: its members follow the global transposition unless the folder (or one around it) plays as written.
    {
        juce::PopupMenu::Item item("Follow Global Transposition");
        item.itemID = 5;
        item.isTicked = session.ownFolderFollowsTransposition(id);
        item.isEnabled = !session.isRecording();
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(command::toggleFollowTransposition);
        menu.addItem(std::move(item));
    }
    // D83: the folder and every track in it.
    {
        const bool off = session.folderDisabled(id);
        juce::PopupMenu::Item item(off ? "Enable Folder" : "Disable Folder");
        item.itemID = 6;
        item.isEnabled = !session.isRecording() && session.folderDisablingParent(id).isEmpty();
        if (commandShortcut) item.shortcutKeyDescription = commandShortcut(command::toggleTrackEnabled);
        menu.addItem(std::move(item));
    }
    menu.addSeparator();
    add(command::unfoldFolder, "Remove Folder (Keep Tracks)");
    add(command::deleteFolder, "Delete Folder and Tracks...");
    return menu;
}
void Arrangement::showFolderMenu(const juce::String& id, juce::Point<int> position)
{
    timeline->cancel();
    session.selectFolder(id);
    if (const auto info = session.folder(id); info.hasBus())
        for (int i = 0; i < session.trackNames().size(); ++i)
            if (session.trackIdentity(i) == info.bus) session.selectTrack(i);
    session.selectFolder(id);
    if (onChanged) onChanged();
    auto menu = folderMenu(id);
    menu.setLookAndFeel(&getLookAndFeel());
    juce::Component::SafePointer<Arrangement> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetScreenArea({position.x, position.y, 1, 1}),
        [safe, id](int result)
        {
            if (!safe || result == 0) return;
            if (result == 1) { safe->renameFolder(id); return; }
            if (result == 2)
            {
                safe->apply(safe->session.moveTracksToFolder(safe->session.selectedTrackIdentities(), id));
                safe->session.selectFolder(id);
                return;
            }
            if (result == 3)
            {
                const auto initial = safe->session.folder(id).colour;
                safe->chooseColour("Folder", initial.getAlpha() > 0 ? initial : safe->session.trackColour({}),
                    [safe, id](juce::Colour colour) { if (safe) safe->apply(safe->session.setFolderColour(id, colour)); });
                return;
            }
            if (result == 4) { safe->apply(safe->session.setFolderColour(id, juce::Colours::transparentBlack)); return; }
            if (result == 5) { safe->apply(safe->session.setFollowsTransposition({}, { id }, !safe->session.ownFolderFollowsTransposition(id))); return; }
            if (result == 6) { safe->apply(safe->session.setTracksDisabled({}, { id }, !safe->session.folderDisabled(id))); return; }
            safe->performFolderCommand(result);
        });
}
void Arrangement::confirmFolderDecision(const juce::String& id, const juce::String& title, const juce::String& message,
                                        const juce::String& action, std::function<void(const juce::String&)> run)
{
    if (awaitingFolderDecision) return;
    awaitingFolderDecision = true;
    juce::Component::SafePointer<Arrangement> safe(this);
    folderConfirmation = juce::AlertWindow::showScopedAsync(juce::MessageBoxOptions()
        .withIconType(juce::MessageBoxIconType::QuestionIcon).withTitle(title).withMessage(message)
        .withAssociatedComponent(this).withButton("Cancel", 0).withButton(action, 1),
        [safe, id, run](int result)
        {
            if (!safe) return;
            safe->awaitingFolderDecision = false;
            if (result == 1 && run) run(id);
        });
}
// D54: every channel with a tick when shown, then the presets. A click toggles one channel.
void Arrangement::showVisibilityMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&getLookAndFeel());
    const auto shortcut = [this](int id) { return commandShortcut ? commandShortcut(id) : juce::String(); };
    menu.addSectionHeader("Shown tracks");
    for (int i = 0; i < session.trackNames().size(); ++i)
    {
        const auto identity = session.trackIdentity(i);
        menu.addItem(1000 + i, session.trackName(identity), true, !session.trackHidden(identity));
    }
    menu.addSeparator();
    juce::PopupMenu::Item all("Show All Tracks");
    all.itemID = command::showAllTracks;
    all.shortcutKeyDescription = shortcut(command::showAllTracks);
    menu.addItem(std::move(all));
    juce::PopupMenu recall;
    const auto presets = session.viewPresets();
    for (int slot = 1; slot <= ProjectSession::viewPresetCount; ++slot)
    {
        const auto found = std::find_if(presets.begin(), presets.end(), [slot](const auto& p) { return p.slot == slot; });
        juce::PopupMenu::Item item(juce::String(slot) + ": " + (found != presets.end() ? found->name : juce::String("(empty)")));
        item.itemID = command::recallViewPreset1 + slot - 1;
        item.isEnabled = found != presets.end();
        item.shortcutKeyDescription = shortcut(item.itemID);
        recall.addItem(std::move(item));
    }
    menu.addSubMenu("Recall View Preset", recall);
    juce::PopupMenu::Item save("Save View Preset...");
    save.itemID = command::saveViewPreset;
    save.shortcutKeyDescription = shortcut(command::saveViewPreset);
    menu.addItem(std::move(save));
    juce::Component::SafePointer<Arrangement> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(),
        [safe](int result)
        {
            if (!safe || result == 0) return;
            if (result >= 1000)
            {
                const auto identity = safe->session.trackIdentity(result - 1000);
                if (identity.isValid()) safe->apply(safe->session.setTracksHidden({ identity }, !safe->session.trackHidden(identity)));
                return;
            }
            if (safe->onCommand) safe->onCommand(result);
        });
}
void Arrangement::showSavePresetMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel(&getLookAndFeel());
    menu.addSectionHeader("Save the shown tracks and folder states to");
    const auto presets = session.viewPresets();
    for (int slot = 1; slot <= ProjectSession::viewPresetCount; ++slot)
    {
        const auto found = std::find_if(presets.begin(), presets.end(), [slot](const auto& p) { return p.slot == slot; });
        menu.addItem(slot, juce::String(slot) + ": " + (found != presets.end() ? found->name + " (replace)" : juce::String("(empty)")));
    }
    juce::Component::SafePointer<Arrangement> safe(this);
    menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(this).withMousePosition(), [safe, presets](int slot)
    {
        if (!safe || slot == 0) return;
        const auto found = std::find_if(presets.begin(), presets.end(), [slot](const auto& p) { return p.slot == slot; });
        auto* window = new juce::AlertWindow("Save view preset " + juce::String(slot), "Name this view.", juce::MessageBoxIconType::NoIcon, safe);
        window->addTextEditor("name", found != presets.end() ? found->name : "View " + juce::String(slot));
        window->addButton("Cancel", 0, juce::KeyPress(juce::KeyPress::escapeKey));
        window->addButton("Save", 1, juce::KeyPress(juce::KeyPress::returnKey));
        window->enterModalState(true, juce::ModalCallbackFunction::create([safe, window, slot](int result)
        {
            if (safe && result == 1) safe->apply(safe->session.saveViewPreset(slot, window->getTextEditorContents("name")));
        }), true);
    });
}
void Arrangement::togglePinTop()
{
    // A selected folder row pins the folder; otherwise the selected root channels.
    if (const auto folder = session.selectedFolder(); folder.isNotEmpty())
    {
        apply(session.setPinnedTop({}, { folder }, !session.folderPinnedTop(folder)));
        return;
    }
    const auto tracks = session.selectedTrackIdentities();
    if (!tracks.empty()) apply(session.setPinnedTop(tracks, {}, !session.pinnedTop(tracks.front())));
}
void Arrangement::performFolderCommand(int id)
{
    const auto target = session.folderTarget();
    switch (id)
    {
        case command::pinToTop: togglePinTop(); return;
        // D94: the folder stays selected, so the command saves it with its tracks.
        case command::saveTrackPreset: if (onCommand) onCommand(id); return;
        case command::newFolder:
        {
            const auto members = session.selectedTrackIdentities();
            if (members.empty()) { if (onError) onError("Select one or more channels to group in a folder."); return; }
            apply(session.createFolder("Folder " + juce::String(session.folders().size() + 1), members));
            return;
        }
        case command::moveFolderMembership:
        {
            // The membership menu lists "no folder" plus every folder; a bus folder also
            // re-routes the moved channels, which the session performs in one transaction.
            juce::PopupMenu menu;
            menu.setLookAndFeel(&getLookAndFeel());
            menu.addSectionHeader("Move " + juce::String(session.selectedTrackIdentities().size()) + " selected channel(s)");
            menu.addItem(1, "No Folder (keep routing)", !session.folderTarget().isEmpty());
            const auto folders = session.folders();
            for (size_t i = 0; i < folders.size(); ++i)
                menu.addItem(static_cast<int>(i) + 10,
                    folders[i].name + (folders[i].hasBus() ? " (bus folder)" : " (visual folder)"),
                    !session.selectedTrackIdentities().empty());
            juce::Component::SafePointer<Arrangement> safe(this);
            const auto members = session.selectedTrackIdentities();
            menu.showMenuAsync(menuAnchor::options(nullptr),
                [safe, members, folders](int result)
                {
                    if (!safe || result == 0) return;
                    const juce::String target = result == 1 ? juce::String()
                        : juce::isPositiveAndBelow(result - 10, static_cast<int>(folders.size()))
                            ? folders[static_cast<size_t>(result - 10)].id : juce::String();
                    safe->apply(safe->session.moveTracksToFolder(members, target));
                });
            return;
        }
        case command::toggleFolder:
        {
            if (target.isEmpty()) { if (onError) onError("Select a folder or a channel inside one."); return; }
            session.setFolderCollapsed(target, !session.folderCollapsed(target));
            session.selectFolder(target);
            if (onChanged) onChanged();
            return;
        }
        case command::folderToBus:
        {
            if (target.isEmpty()) { if (onError) onError("Select a folder to convert."); return; }
            const auto info = session.folder(target);
            if (info.id.isEmpty()) { if (onError) onError("Folder no longer exists."); return; }
            if (info.hasBus()) { if (onError) onError("This folder is already a bus folder."); return; }
            confirmFolderDecision(target, "Convert folder to bus?",
                session.folderOutputPreview(target) + "\n\nSends and effect state are preserved; the conversion is undoable.",
                "Convert to bus", [safe = juce::Component::SafePointer<Arrangement>(this)](const juce::String& id)
                {
                    if (!safe) return;
                    safe->apply(safe->session.convertFolderToBus(id));
                    safe->session.selectFolder(id);
                });
            return;
        }
        case command::folderToVisual:
        {
            if (target.isEmpty()) { if (onError) onError("Select a bus folder to convert."); return; }
            const auto info = session.folder(target);
            if (!info.hasBus()) { if (onError) onError("This folder is already visual-only."); return; }
            const auto conflicts = session.folderConversionConflicts(target);
            if (conflicts.isNotEmpty())
            {
                if (onError) onError("Conversion back needs explicit handling:\n" + conflicts);
                return;
            }
            confirmFolderDecision(target, "Convert bus folder to visual?",
                "Member outputs return to the routing they had before the conversion and the folder bus channel is removed.\n\n"
                + session.folderOutputPreview(target).replace("Bus \"", "the previous output of \""),
                "Convert to visual", [safe = juce::Component::SafePointer<Arrangement>(this)](const juce::String& id)
                {
                    if (!safe) return;
                    safe->apply(safe->session.convertFolderToVisual(id));
                    safe->session.selectFolder(id);
                });
            return;
        }
        case command::unfoldFolder:
        {
            if (target.isEmpty()) { if (onError) onError("Select a folder to remove."); return; }
            confirmFolderDecision(target, "Remove folder?",
                "The folder is removed and its channels are kept, in their current order and routing.",
                "Remove folder", [safe = juce::Component::SafePointer<Arrangement>(this)](const juce::String& id)
                { if (safe) safe->apply(safe->session.removeFolder(id)); });
            return;
        }
        case command::deleteFolder:
        {
            if (target.isEmpty()) { if (onError) onError("Select a folder to delete."); return; }
            const auto info = session.folder(target);
            juce::StringArray names;
            for (const auto& identity : session.folderTracks(target)) names.add(session.trackName(identity));
            confirmFolderDecision(target, "Delete folder and its channels?",
                "This deletes the folder and " + juce::String(names.size()) + " channel(s)"
                + (names.isEmpty() ? juce::String() : ": " + names.joinIntoString(", "))
                + ". Incoming routes are disconnected. This can be undone.",
                "Delete folder and channels", [safe = juce::Component::SafePointer<Arrangement>(this)](const juce::String& id)
                { if (safe) safe->apply(safe->session.deleteFolderWithContents(id)); });
            return;
        }
        default: break;
    }
}
void Arrangement::renameTrack(const juce::ValueTree& identity)
{
    timeline->beginRename(identity);
}
void Arrangement::renamePart(const juce::ValueTree& identity)
{
    timeline->beginPartRename(identity);
}
struct Arrangement::ColourDialogWindow : juce::DialogWindow
{
    // Any close gesture (X, Escape) cancels the preview without touching the model.
    ColourDialogWindow(Arrangement& a, juce::String title, juce::Colour background)
        : DialogWindow(title, background, true, true), owner(a) {}
    void closeButtonPressed() override { owner.cancelColour(); }
    Arrangement& owner;
};
void Arrangement::chooseColour(const juce::String& what, juce::Colour initial, std::function<void(juce::Colour)> applyColour)
{
    if (colourDialog) return;
    timeline->cancel();
    auto* chooser = new ColourPicker(what, initial);
    chooser->onApply = [this](juce::Colour colour) { confirmColour(colour); };
    chooser->onCancel = [this] { cancelColour(); };
    auto* window = new ColourDialogWindow(*this, what + " Colour", palette::background);
    window->setUsingNativeTitleBar(true);
    window->setResizable(true, false);
    window->setContentOwned(chooser, true);
    window->setAssociatedComponent(this);
    window->centreAroundComponent(this, 470, 370);
    window->setVisible(true);
    colourDialog.reset(window);
    colourApply = std::move(applyColour);
}
void Arrangement::chooseTrackColour(const juce::ValueTree& identity)
{
    if (!identity.isValid()) return;
    // The track header and all its parts use the chosen colour.
    chooseColour("Track", session.trackColour(identity), [this, identity](juce::Colour colour)
    { apply(session.setTrackColour(identity, colour)); });
}
void Arrangement::confirmColour(const juce::Colour& colour)
{
    const auto applyColour = std::exchange(colourApply, {});
    cancelColour();
    if (applyColour) applyColour(colour);
}
void Arrangement::cancelColour()
{
    colourApply = {};
    if (colourDialog)
    {
        colourDialog->setVisible(false);
        colourDialog.reset();
    }
}
void Arrangement::setPlayhead(double projectBeat)
{
    timeline->setPlayhead(projectBeat);
    timeline->lane.setPlayhead(projectBeat);
    timeline->markers.setPlayhead(projectBeat);
    timeline->chords.setPlayhead(projectBeat);
    timeline->transposition.setPlayhead(projectBeat);
    timeline->blocks.setPlayhead(projectBeat);
    juce::Rectangle<int> area;
    if (const auto recording = session.recordingPreview())
    {
        if (const auto end = recording->part.start + recording->part.length + 4; end > timeline->axisEnd)
        {
            timeline->axisEnd = end;
            layoutAxis(horizontalView());
        }
        if (const auto rect = timeline->bounds(recording->part); !rect.isEmpty()) area = rect.getSmallestIntegerContainer().expanded(2);
    }
    // D106: each recording audio track's region grows the same way.
    for (const auto& recording : session.audioRecordingPreviews())
    {
        if (const auto end = recording.part.start + recording.part.length + 4; end > timeline->axisEnd)
        {
            timeline->axisEnd = end;
            layoutAxis(horizontalView());
        }
        if (const auto rect = timeline->bounds(recording.part); !rect.isEmpty())
            area = area.isEmpty() ? rect.getSmallestIntegerContainer().expanded(2) : area.getUnion(rect.getSmallestIntegerContainer().expanded(2));
    }
    // Only the growing take changes; its previous area also clears a shrink (a loop pass) and the end of recording.
    if (!area.isEmpty() || !recordingArea.isEmpty()) timeline->repaint(area.getUnion(recordingArea));
    recordingArea = area;
}
void Arrangement::revealPlayhead(double projectBeat)
{
    const auto x = timeline->xOfBeatExact(projectBeat);
    const int viewX = viewport.getViewPositionX();
    if (x >= viewX + timeline->labelWidth && x < viewX + viewport.getMaximumVisibleWidth() - 8) return;
    // Past the content the timeline grows by a page, as it does for a recording, so the view can follow.
    timeline->axisEnd = std::max(timeline->axisEnd, projectBeat + viewport.getMaximumVisibleWidth() / timeline->scale);
    layoutAxis(x + timeline->axisOffset - timeline->labelWidth - 24);
}
void Arrangement::showNoteLength(double beats)
{
    const double values[] { 0.25, 0.5, 1, 2, 4 };
    for (int i = 0; i < 5; ++i)
        if (std::abs(values[i] - beats) < 1.0e-9) noteLengthBox.setSelectedId(i + 1, juce::dontSendNotification);
}
void Arrangement::refresh()
{
    bool inlineTrack = false;
    for (int i = 0; i < session.trackNames().size(); ++i) inlineTrack |= session.inlineEditing(session.trackIdentity(i));
    noteLengthBox.setVisible(inlineTrack);
    timeline->setScale(session.viewZoom().arrangementPixelsPerBeat);
    updateWaveformZoomButton();
    gainLinesButton.setToggleState(session.showGainLines(), juce::dontSendNotification);
    syncGrid();
    setPlayhead(session.positionInBeats());
    timeline->cancel();
    timeline->lane.refresh();
    timeline->markers.refresh();
    timeline->chords.refresh();
    timeline->transposition.refresh();
    timeline->blocks.refresh();
    displayed = session.parts();
    const auto names = session.trackNames();
    timeline->setTitle(names.isEmpty() ? "No tracks yet. Add a track or import MIDI." : "MIDI arrangement");
    double end = 32;
    for (const auto& part : displayed)
        end = std::max(end, part.start + part.length + 16);
    timeline->rebuildRows();
    timeline->axisEnd = end;
    timeline->setSize(timeline->getWidth(), std::max(viewport.getMaximumVisibleHeight(), timeline->contentHeight()));
    layoutAxis(horizontalView());
    timeline->updateControls();
    timeline->repaint();
    updateFitButtons();
}
void Arrangement::setScale(double pixelsPerBeat, double view)
{
    auto zoom = session.viewZoom();
    zoom.arrangementPixelsPerBeat = pixelsPerBeat;
    session.setViewZoom(zoom);
    refresh();
    layoutAxis(view);
}
double Arrangement::horizontalView() const { return viewport.getViewPositionX() + timeline->axisOffset; }
void Arrangement::scrollHorizontally(double view) { layoutAxis(view); }
void Arrangement::layoutAxis(double wanted)
{
    auto& t = *timeline;
    const double visible = viewport.getMaximumVisibleWidth();
    const double total = std::max(visible, std::round(t.labelWidth + t.axisEnd * t.scale));
    const double view = std::clamp(std::round(wanted), 0.0, std::max(0.0, total - visible));
    // While the arrangement fits in the window, the window is the arrangement (offset 0), as before D105.
    double width = total, offset = 0;
    if (total > Timeline::axisWindow)
    {
        // The window stays put while the view is at least a page inside it (or at the arrangement's end), so drags
        // and scrolling keep their coordinates; past that it re-centres on the view by whole pixels. During a drag it
        // moves only when the view would leave it.
        width = Timeline::axisWindow;
        offset = std::clamp(t.axisOffset, 0.0, total - width);
        const auto at = view - offset;
        const bool dragging = juce::Desktop::getInstance().getMainMouseSource().isDragging();
        const auto margin = dragging ? 0.0 : visible;
        const bool keep = (at >= margin || offset <= 0) && (at + visible + margin <= width || offset >= total - width)
                       && at >= 0 && at + visible <= width;
        if (!keep) offset = std::clamp(std::round(view - (width - visible) / 2), 0.0, total - width);
    }
    const bool moved = offset != t.axisOffset;
    t.axisOffset = offset;
    const juce::ScopedValueSetter<bool> laying(layingAxis, true);
    if (t.getWidth() != static_cast<int>(width)) t.setSize(static_cast<int>(width), t.getHeight());
    viewport.setViewPosition(static_cast<int>(view - offset), viewport.getViewPositionY());
    if (moved)
    {
        t.updateControls();
        t.repaint();
    }
    scrollBars.update();
}
void Arrangement::zoom(double factor, std::optional<int> anchorX)
{
    // The track column is sticky, so viewport x maps to content x + scroll.
    const auto anchor = anchorX.value_or(timeline->labelWidth);
    const auto beat = timeline->beatOfX(viewport.getViewPositionX() + anchor);
    const auto scale = std::clamp(timeline->scale * factor, ProjectSession::ViewZoom::minArrangement,
                                  ProjectSession::ViewZoom::maxArrangement);
    setScale(scale, timeline->labelWidth + beat * scale - anchor);
}
void Arrangement::zoomTracks(bool in, std::optional<int> anchorY)
{
    std::vector<std::pair<juce::ValueTree, int>> heights;
    double ratio = 0;
    for (int i = 0; i < session.trackNames().size(); ++i)
    {
        const auto track = session.trackIdentity(i);
        const auto height = session.trackHeight(track);
        // Every step moves at least one pixel, so small tracks still grow and shrink.
        const auto next = std::clamp(in ? std::max(height + 1, juce::roundToInt(height * 1.25))
                                        : std::min(height - 1, juce::roundToInt(height / 1.25)),
                                     trackHeight::minimum, trackHeight::maximum);
        heights.emplace_back(track, next);
        if (next != height && ratio == 0) ratio = static_cast<double>(next) / height;
    }
    if (ratio == 0) return; // Every track is already at the limit: no undo step.
    const auto header = timeline->headerHeight();
    const auto anchor = anchorY.value_or(header);
    const auto content = viewport.getViewPositionY() + anchor - header;
    const auto result = session.setTrackHeights(heights);
    apply(result);
    if (result.failed()) return;
    refresh();
    viewport.setViewPosition(viewport.getViewPositionX(), std::max(0, juce::roundToInt(content * ratio) + header - anchor));
}
std::map<juce::String, juce::ValueTree> Arrangement::tracksById() const
{
    std::map<juce::String, juce::ValueTree> tracks;
    for (int i = 0, count = session.trackNames().size(); i < count; ++i)
    {
        const auto track = session.trackIdentity(i);
        tracks.emplace(track[tracktion::IDs::id].toString(), track);
    }
    return tracks;
}
Arrangement::Fit Arrangement::fitState(bool width, const std::vector<juce::String>& tracks) const
{
    if (width) return { timeline->scale, horizontalView(), viewport.getMaximumVisibleWidth(), {} };
    Fit fit { 0, static_cast<double>(viewport.getViewPositionY()), viewport.getMaximumVisibleHeight(), {} };
    if (tracks.empty()) return fit;
    const auto byId = tracksById();
    for (const auto& id : tracks)
        if (const auto found = byId.find(id); found != byId.end()) fit.heights.emplace_back(id, session.trackHeight(found->second));
    return fit;
}
bool Arrangement::restoreFit(int id)
{
    if (!fitActive(id)) return false;
    auto& fits = session.arrangementFits();
    if (id == command::fitArrangementWidth)
    {
        fits.afterWidth.active = false;
        setScale(fits.beforeWidth.scale, fits.beforeWidth.view);
    }
    else
    {
        fits.afterHeight.active = false;
        std::vector<std::pair<juce::ValueTree, int>> heights;
        const auto byId = tracksById();
        for (const auto& [track, height] : fits.beforeHeight.heights)
            if (const auto found = byId.find(track); found != byId.end()) heights.emplace_back(found->second, height);
        apply(session.setTrackHeights(heights));
        refresh();
        viewport.setViewPosition(viewport.getViewPositionX(), static_cast<int>(fits.beforeHeight.view));
    }
    updateFitButtons();
    return true;
}
void Arrangement::forgetEndedFits()
{
    auto& fits = session.arrangementFits();
    fits.afterWidth.active = fitActive(command::fitArrangementWidth);
    fits.afterHeight.active = fitActive(command::fitArrangementHeight);
}
void Arrangement::restoreFitView()
{
    const auto& fits = session.arrangementFits();
    if (fits.afterWidth.active) layoutAxis(fits.afterWidth.view);
    if (fits.afterHeight.active) viewport.setViewPosition(viewport.getViewPositionX(), static_cast<int>(fits.afterHeight.view));
    updateFitButtons();
}
void Arrangement::fitWidth()
{
    if (restoreFit(command::fitArrangementWidth)) return;
    const auto parts = session.parts();
    auto end = session.projectRange().end;
    for (const auto& part : parts) end = std::max(end, part.start + part.length);
    // An empty project still shows its first 16 bars.
    if (parts.empty())
        if (const auto bars = session.barsInRange(0, 16 * 256.0); bars.size() >= 16) end = std::max(end, bars[15].start + bars[15].length);
    const auto width = viewport.getMaximumVisibleWidth() - timeline->labelWidth;
    if (!(end > 0) || width <= 0) return;
    auto& fits = session.arrangementFits();
    fits.beforeWidth = fitState(true);
    setScale(width / end, 0);
    fits.afterWidth = fitState(true);
    fits.afterWidth.active = true;
    updateFitButtons();
}
std::vector<int> Arrangement::fitHeightRows() const
{
    // Every visible channel row, whatever the selection; folder headers never count.
    std::vector<int> all;
    for (int r = 0; r < static_cast<int>(timeline->rows.size()); ++r)
    {
        const auto& row = timeline->rows[static_cast<size_t>(r)];
        if (!row.isFolder && row.track >= 0) all.push_back(r);
    }
    return all;
}
void Arrangement::fitHeight()
{
    if (restoreFit(command::fitArrangementHeight)) return;
    const auto targets = fitHeightRows();
    if (targets.empty()) return;
    auto& t = *timeline;
    const auto isTarget = [&targets](int r) { return std::find(targets.begin(), targets.end(), r) != targets.end(); };
    // The span from the first to the last scrolling target fills the area under the sticky header;
    // the rows in between that are not targets, and the sticky pinned block, keep their height.
    int first = -1, last = -1, others = 0;
    for (const auto r : targets) if (r < t.pinnedStart) { if (first < 0) first = r; last = r; }
    for (int r = 0; r < static_cast<int>(t.rows.size()); ++r)
        if (!isTarget(r) && ((first >= 0 && r > first && r < last) || r >= t.pinnedStart)) others += t.height(r);
    const auto available = viewport.getMaximumVisibleHeight() - t.headerHeight() - others;
    const auto height = std::clamp(available / static_cast<int>(targets.size()), trackHeight::minimum, trackHeight::maximum);
    std::vector<juce::String> tracks;
    std::vector<std::pair<juce::ValueTree, int>> fitted;
    for (const auto r : targets)
    {
        const auto track = session.trackIdentity(t.rows[static_cast<size_t>(r)].track);
        tracks.push_back(track[tracktion::IDs::id].toString());
        fitted.emplace_back(track, height);
    }
    const auto before = fitState(false, tracks);
    const auto result = session.setTrackHeights(fitted);
    apply(result);
    if (result.failed()) return;
    refresh();
    if (first >= 0) viewport.setViewPosition(viewport.getViewPositionX(), t.top(first) - t.headerHeight());
    auto& fits = session.arrangementFits();
    fits.beforeHeight = before;
    fits.afterHeight = fitState(false, tracks);
    fits.afterHeight.active = true;
    updateFitButtons();
}
void Arrangement::resized()
{
    // One tool row above the timeline and nothing else: parts and tracks are chosen on the surface
    // itself (click, context menu, inline rename), so no selector row duplicates the model.
    auto row = getLocalBounds().removeFromTop(28);
    int x = 0;
    // D77: the Show Gain Lines toggle right after Paint (composer, 2026-11-19).
    for (auto* button : std::initializer_list<juce::Button*> { &selectButton, &drawButton, &paintButton, &gainLinesButton, &eraseButton, &cutButton, &glueButton, &shapeButton })
    { button->setBounds(row.getX() + x, row.getY(), 28, 28); x += 32; }
    // The board: the shape menu right beside the Shape tool, then the project grid.
    shapeMenu.setBounds(row.getX() + x + 2, row.getY() + 2, 150, 24);
    x += 162;
    snapLabel.setBounds(row.getX() + x, row.getY() + 2, 40, 24);
    x += 40;
    gridBox.setBounds(row.getX() + x, row.getY() + 2, 112, 24);
    gridFeelBox.setBounds(row.getX() + x + 118, row.getY() + 2, 92, 24);
    x += 216;
    noteLengthBox.setBounds(row.getX() + x + 8, row.getY() + 2, 96, style::metrics::controlHeight);
    fitHeightButton.setBounds(row.removeFromRight(28));
    row.removeFromRight(4);
    fitWidthButton.setBounds(row.removeFromRight(28));
    scrollBars.layout({ 0, 36, getWidth(), getHeight() - 36 });
    setTrackColumnWidth(trackColumnWidth());
    refresh();
}
}
