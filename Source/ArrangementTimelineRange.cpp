#include "ArrangementTimeline.h"
#include "Commands.h"

// D112: the range gestures (the Range tool, Control-drag and the part zones of Select) and how the range and the
// cursor are drawn. D113: the ruler gesture that selects timeline time, how it is drawn, and the commands that act on it.
namespace composer
{
bool Arrangement::Timeline::rangeRow(int row) const
{
    if (row < 0 || row >= static_cast<int>(rows.size())) return false;
    const auto& r = rows[static_cast<size_t>(row)];
    return !r.isFolder && !r.takeLane() && !r.automationLane() && !r.addLane && r.track >= 0
        && trackRole::acceptsClips(owner.session.role(owner.session.trackIdentity(r.track)));
}

// The upper half of a part, where Select makes a range when the setting is on.
bool Arrangement::Timeline::partZoneAt(juce::Point<float> position) const
{
    if (owner.tool != Arrangement::Tool::select || !owner.session.partZones()) return false;
    const auto part = partAt(position);
    return part && position.y < bounds(*part).getCentreY();
}

bool Arrangement::Timeline::rangeGestureAt(juce::Point<float> position, juce::ModifierKeys mods) const
{
    if (position.y < bodyTop() || position.x < owner.viewport.getViewPositionX() + labelWidth || !rangeRow(rowAt(position.y))) return false;
    if (owner.tool == Arrangement::Tool::range) return true;
    if (owner.tool != Arrangement::Tool::select) return false;
    if (mods.isCtrlDown()) return true;
    // Cmd toggles a part and Shift extends the part selection, in either half.
    return !mods.isCommandDown() && !mods.isShiftDown() && partZoneAt(position);
}

void Arrangement::Timeline::beginRange(const juce::MouseEvent& e)
{
    const int row = rowAt(e.position.y);
    const auto anchor = std::max(0.0, snapAudio(beatAt(e.position.x), e.mods.isAltDown()));
    partKeyboardTarget = true;
    owner.session.selectRange({ owner.session.trackIdentity(rows[static_cast<size_t>(row)].track) }, anchor, anchor);
    if (owner.onChanged) owner.onChanged();
    // The refresh cancels gestures: arm the drag afterwards.
    rangeDrag = RangeDrag { e.position, anchor, row, false };
    repaint();
}

void Arrangement::Timeline::dragRange(const juce::MouseEvent& e)
{
    if (!rangeDrag->moved && e.position.getDistanceFrom(rangeDrag->down) <= 2.0f) return;
    rangeDrag->moved = true;
    const auto end = std::max(0.0, snapAudio(beatAt(e.position.x), e.mods.isAltDown()));
    // The pointer above or below the tracks keeps the last track it can reach.
    int row = rowAt(e.position.y);
    if (row < 0) row = e.position.y < bodyTop() ? 0 : static_cast<int>(rows.size()) - 1;
    std::vector<juce::ValueTree> tracks;
    for (int r = std::min(row, rangeDrag->row); r <= std::max(row, rangeDrag->row); ++r)
        if (rangeRow(r)) tracks.push_back(owner.session.trackIdentity(rows[static_cast<size_t>(r)].track));
    // A drag back to its start leaves the cursor on the track where it began.
    if (std::abs(end - rangeDrag->anchor) < range::epsilon) tracks = { owner.session.trackIdentity(rows[static_cast<size_t>(rangeDrag->row)].track) };
    owner.session.selectRange(tracks, rangeDrag->anchor, end);
    repaint();
}

void Arrangement::Timeline::finishRange()
{
    rangeDrag.reset();
    if (owner.onChanged) owner.onChanged();
    // The status bar names what the range takes, with the live bindings; a cursor takes nothing.
    const auto selection = owner.session.rangeSelection();
    if (selection && selection->cursor() && owner.onReadout) owner.onReadout({});
    else if (selection && owner.onReadout && owner.commandShortcut)
    {
        const auto count = static_cast<int>(selection->tracks.size());
        auto text = "Range " + juce::String(count) + (count == 1 ? " track" : " tracks");
        for (const auto& [id, label] : { std::pair { int(command::deleteSelection), "Delete" }, std::pair { int(command::rangeDeleteCloseGap), "Delete and close gap" },
                                         std::pair { int(command::cutSelection), "Cut" }, std::pair { int(command::copy), "Copy" },
                                         std::pair { int(command::duplicate), "Duplicate" } })
            if (const auto key = owner.commandShortcut(id).upToFirstOccurrenceOf(" / ", false, false); key.isNotEmpty())
                text << juce::String::fromUTF8(" · ") << key << " " << label;
        owner.onReadout(text + juce::String::fromUTF8(" · Esc Clear"));
    }
    repaint();
}

juce::String Arrangement::Timeline::rangeReadout(const range::Selection& selection) const
{
    const auto position = [this](double beat) { return owner.session.formatPosition(timecode::Format::bars, beat); };
    const auto separator = juce::String::fromUTF8(" · ");
    if (selection.cursor())
        return position(selection.start) + separator + clockText(owner.session.secondsAtBeat(selection.start), 4) + separator
             + (owner.session.tabTargetMode() == range::Target::zeroCrossing ? "zero crossing" : "transient or part edge");
    // The length in bars, beats and ticks of the meter at the start.
    const auto meter = owner.session.timeSignatureAt(selection.start);
    const auto unit = 4.0 / meter.denominator;
    auto ticks = static_cast<std::int64_t>(std::llround(selection.length() * 960.0));
    const auto perBeat = static_cast<std::int64_t>(std::llround(unit * 960.0)), perBar = perBeat * meter.numerator;
    const auto bars = ticks / perBar;
    ticks %= perBar;
    const auto length = juce::String(bars) + "." + juce::String(ticks / perBeat) + "." + juce::String(ticks % perBeat).paddedLeft('0', 3);
    const auto count = static_cast<int>(selection.tracks.size());
    return juce::String(count) + (count == 1 ? " track" : " tracks") + separator + position(selection.start)
         + juce::String::fromUTF8(" → ") + position(selection.end) + separator + length;
}

void Arrangement::Timeline::paintRange(juce::Graphics& g)
{
    const auto selection = owner.session.rangeSelection();
    if (!selection) return;
    const juce::Graphics::ScopedSaveState saved(g);
    g.reduceClipRegion(owner.viewport.getViewPositionX() + labelWidth, 0, std::max(0, getWidth() - labelWidth), getHeight());
    const auto x = static_cast<float>(std::clamp(xOfBeatExact(selection->start), -farEdge, getWidth() + farEdge));
    const auto right = static_cast<float>(std::clamp(xOfBeatExact(selection->end), -farEdge, getWidth() + farEdge));
    std::optional<juce::Rectangle<float>> first, last;
    size_t drawn = 0;
    for (int r = 0; r < static_cast<int>(rows.size()); ++r)
    {
        if (!rangeRow(r) || (paintingTopBlock && r >= topEnd)) continue;
        const auto identity = owner.session.trackIdentity(rows[static_cast<size_t>(r)].track);
        if (std::find(selection->tracks.begin(), selection->tracks.end(), identity) == selection->tracks.end()) continue;
        const juce::Rectangle<float> box { x, static_cast<float>(top(r)), std::max(1.0f, right - x), static_cast<float>(height(r)) };
        if (!first) first = box;
        last = box;
        ++drawn;
        if (!selection->cursor()) { style::paintRangeOverlay(g, box, true); continue; }
        g.setColour(style::colours::accent);
        g.fillRect(x - 0.5f, box.getY() + 1.0f, 1.0f, box.getHeight() - 2.0f);
        g.fillRect(x - 3.5f, box.getY() + 1.0f, 7.0f, 1.0f);
        g.fillRect(x - 3.5f, box.getBottom() - 2.0f, 7.0f, 1.0f);
    }
    // A cursor's chip sits at the top of its row, a range's at the foot of its last one (once, even across the pinned block).
    if (first && (!paintingTopBlock || drawn == selection->tracks.size()))
        paintFadeChip(g, x, selection->cursor() ? chipTop(*first, 20.0f) : last->getBottom() - 23.0f, rangeReadout(*selection));
}

// The range's stretch of the ruler.
void Arrangement::Timeline::paintRangeRuler(juce::Graphics& g)
{
    const auto selection = owner.session.rangeSelection();
    if (!selection || selection->cursor()) return;
    const auto left = static_cast<double>(owner.viewport.getViewPositionX() + labelWidth);
    const auto from = std::max(left, std::min(xOfBeatExact(selection->start), getWidth() + farEdge));
    const auto to = std::min(static_cast<double>(getWidth()), xOfBeatExact(selection->end));
    if (to <= from) return;
    g.setColour(style::colours::accent.withAlpha(0.22f));
    g.fillRect(static_cast<float>(from), 0.0f, static_cast<float>(to - from), static_cast<float>(rowsHeight()));
}

bool Arrangement::Timeline::playheadGripAt(float x) const
{
    return std::abs(x - xOfBeat(owner.session.positionInBeats())) <= 5.0f;
}

void Arrangement::Timeline::beginTimeline(const juce::MouseEvent& e)
{
    // Nothing happens to the playhead or the transport on the press: a click locates on release.
    timelineDrag = TimelineDrag { e.position, std::max(0.0, snapAudio(beatAt(e.position.x), e.mods.isAltDown())), false };
}

void Arrangement::Timeline::dragTimeline(const juce::MouseEvent& e)
{
    if (!timelineDrag->moved && e.position.getDistanceFrom(timelineDrag->down) <= 3.0f) return;
    const auto first = !timelineDrag->moved;
    const auto armed = *timelineDrag;
    timelineDrag->moved = true;
    const auto end = std::max(0.0, snapAudio(beatAt(e.position.x), e.mods.isAltDown()));
    partKeyboardTarget = true;
    // A drag back to its start selects nothing.
    if (std::abs(end - armed.anchor) < range::epsilon) owner.session.clearRange();
    else owner.session.selectTimeline(armed.anchor, end);
    if (first && owner.onChanged)
    {
        owner.onChanged();
        timelineDrag = armed; // the refresh cancels gestures: arm the drag afterwards
        timelineDrag->moved = true;
    }
    owner.repaint();
    repaint();
}

void Arrangement::Timeline::finishTimeline(const juce::MouseEvent&)
{
    const auto drag = *timelineDrag;
    timelineDrag.reset();
    if (!drag.moved)
    {
        scrubTo(drag.down.x, true); // a click locates the playhead
        return;
    }
    if (owner.onChanged) owner.onChanged();
    // The status bar names what the selection takes, with the live bindings.
    const auto selection = owner.session.timelineSelection();
    if (selection && owner.onReadout && owner.commandShortcut)
    {
        auto text = juce::String("Timeline");
        for (const auto& [id, label] : { std::pair { int(command::deleteSelection), "Delete" }, std::pair { int(command::rangeDeleteCloseGap), "Delete and close gap" },
                                         std::pair { int(command::cutSelection), "Cut" }, std::pair { int(command::copy), "Copy" },
                                         std::pair { int(command::duplicate), "Duplicate" } })
            if (const auto key = owner.commandShortcut(id).upToFirstOccurrenceOf(" / ", false, false); key.isNotEmpty())
                text << juce::String::fromUTF8(" · ") << key << " " << label;
        owner.onReadout(text + juce::String::fromUTF8(" · Esc Clear"));
    }
    repaint();
}

// The selection over the ruler, the global lanes and every row, from the label column to the right edge.
void Arrangement::Timeline::paintTimeline(juce::Graphics& g)
{
    const auto selection = owner.session.timelineSelection();
    if (!selection) return;
    const auto x = static_cast<float>(std::clamp(xOfBeatExact(selection->start), -farEdge, getWidth() + farEdge));
    const auto right = static_cast<float>(std::clamp(xOfBeatExact(selection->end), -farEdge, getWidth() + farEdge));
    const auto y = static_cast<float>(owner.viewport.getViewPositionY());
    style::paintRangeOverlay(g, { x, y, std::max(1.0f, right - x), static_cast<float>(getHeight()) - y }, true);
    const auto position = [this](double beat) { return owner.session.formatPosition(timecode::Format::bars, beat); };
    const auto meter = owner.session.timeSignatureAt(selection->start);
    const auto unit = 4.0 / meter.denominator;
    auto ticks = static_cast<std::int64_t>(std::llround(selection->length() * 960.0));
    const auto perBeat = static_cast<std::int64_t>(std::llround(unit * 960.0)), perBar = perBeat * meter.numerator;
    const auto bars = ticks / perBar;
    ticks %= perBar;
    const auto length = juce::String(bars) + "." + juce::String(ticks / perBeat) + "." + juce::String(ticks % perBeat).paddedLeft('0', 3);
    paintFadeChip(g, x, static_cast<float>(bodyTop()) + 6.0f,
                  "Timeline" + juce::String::fromUTF8(" · ") + position(selection->start) + juce::String::fromUTF8(" → ") + position(selection->end)
                  + juce::String::fromUTF8(" · ") + length);
}

std::vector<juce::ValueTree> Arrangement::rangePasteTracks() const
{
    std::vector<juce::ValueTree> result;
    const int first = timeline->rowOfTrack(session.selectedTrackIndex());
    if (first >= 0)
        for (int row = first; row < static_cast<int>(timeline->rows.size()); ++row)
            if (timeline->rangeRow(row)) result.push_back(session.trackIdentity(timeline->rows[static_cast<size_t>(row)].track));
    return result;
}

// The D92 question, asked only when a note crosses an edge the edit cuts.
void Arrangement::askRangeNotes(bool crosses, std::function<void(bool)> then)
{
    if (!crosses) { then(true); return; }
    cutConfirmation = style::Dialog::showScopedAsync(style::Dialog::Options().withTitle("Split notes at the range edges?")
        .withMessage("Cut the crossing notes at the edges, or keep each one whole in the part where it starts?")
        .withAssociatedComponent(this).withButton("Split notes", 1).withButton("Keep notes whole", 2).withButton("Cancel", 0),
        [safe = juce::Component::SafePointer<Arrangement>(this), then = std::move(then)](int result)
        { if (safe && result != 0) then(result == 1); });
}

bool Arrangement::performRangeCommand(int id)
{
    const auto selection = session.rangeSelection();
    if (id == command::tabTargetNext)
    {
        session.setTabTargetMode(session.tabTargetMode() == range::Target::zeroCrossing ? range::Target::transient : range::Target::zeroCrossing);
        refresh();
        return true;
    }
    if (id == command::tabForward || id == command::tabBack || id == command::tabExtendForward || id == command::tabExtendBack)
    {
        const bool forward = id == command::tabForward || id == command::tabExtendForward;
        const bool extend = id == command::tabExtendForward || id == command::tabExtendBack;
        if (!session.moveRangeCursor(forward, extend, session.tabTargetMode())) return true;
        const auto moved = session.rangeSelection();
        if (onChanged) onChanged();
        if (moved) revealPlayhead(forward ? moved->end : moved->start);
        timeline->repaint();
        return true;
    }
    // The chord, transpose and automation selections keep their own edit commands.
    if (tempoKeysTarget() || markerKeysTarget() || chordKeysTarget() || transposeKeysTarget() || hasAutomationSelection()
        || timeline->gainPointsSelected()) return false;
    if (performTimelineCommand(id)) return true;
    if (id == command::paste)
    {
        if (!session.canPasteRange()) return false;
        const auto tracks = rangePasteTracks();
        const auto at = session.positionInBeats();
        askRangeNotes(session.pasteCrossesNotes(tracks, at), [this, tracks, at](bool cutNotes)
        { apply(session.pasteRange(tracks, at, cutNotes)); });
        timeline->partKeyboardTarget = true;
        return true;
    }
    if (!selection || !timeline->partKeyboardTarget) return false;
    const bool cursor = selection->cursor();
    if (id == command::splitAtPlayhead)
        askRangeNotes(session.rangeCrossesNotes(), [this](bool cutNotes) { apply(session.splitRange(cutNotes)); });
    else if (id == command::copy)
    {
        if (!cursor)
            askRangeNotes(session.rangeCrossesNotes(), [this](bool cutNotes) { apply(session.copyRange(cutNotes)); });
    }
    else if (id == command::deleteSelection || id == command::cutSelection)
    {
        if (!cursor)
            askRangeNotes(session.rangeCrossesNotes(), [this, cut = id == command::cutSelection](bool cutNotes)
            {
                if (cut)
                    if (const auto copied = session.copyRange(cutNotes); copied.failed()) { apply(copied); return; }
                apply(session.deleteRange(cutNotes));
            });
    }
    else if (id == command::rangeDeleteCloseGap || id == command::rangeCutCloseGap)
    {
        if (!cursor)
            askRangeNotes(session.rangeCrossesNotes(), [this, cut = id == command::rangeCutCloseGap](bool cutNotes)
            {
                if (cut)
                    if (const auto copied = session.copyRange(cutNotes); copied.failed()) { apply(copied); return; }
                apply(session.deleteRangeAndCloseGap(cutNotes));
            });
    }
    else if (id == command::duplicate)
    {
        if (!cursor)
            askRangeNotes(session.rangeCrossesNotes(), [this](bool cutNotes) { apply(session.duplicateRange(cutNotes)); });
    }
    else return false;
    return true;
}

// D113: the existing edit commands act on the timeline selection when there is one.
bool Arrangement::performTimelineCommand(int id)
{
    if (id == command::paste)
    {
        if (!session.canPasteTimeline()) return false;
        const auto at = session.positionInBeats();
        askRangeNotes(session.pasteTimelineCrossesNotes(at), [this, at](bool cutNotes) { apply(session.pasteTimeline(at, cutNotes)); });
        timeline->partKeyboardTarget = true;
        return true;
    }
    const auto selection = session.timelineSelection();
    if (!selection || !timeline->partKeyboardTarget) return false;
    const auto notes = [this](std::function<void(bool)> then) { askRangeNotes(session.timelineCrossesNotes(), std::move(then)); };
    if (id == command::splitAtPlayhead) notes([this](bool cutNotes) { apply(session.splitTimeline(cutNotes)); });
    else if (id == command::copy) notes([this](bool cutNotes) { apply(session.copyTimeline(cutNotes)); });
    else if (id == command::deleteSelection || id == command::cutSelection)
        notes([this, cut = id == command::cutSelection](bool cutNotes)
        {
            if (cut)
                if (const auto copied = session.copyTimeline(cutNotes); copied.failed()) { apply(copied); return; }
            apply(session.deleteTimeline(cutNotes));
        });
    else if (id == command::rangeDeleteCloseGap || id == command::rangeCutCloseGap)
        notes([this, cut = id == command::rangeCutCloseGap](bool cutNotes)
        {
            if (cut)
                if (const auto copied = session.copyTimeline(cutNotes); copied.failed()) { apply(copied); return; }
            apply(session.deleteTimelineAndCloseGap(cutNotes));
        });
    else if (id == command::duplicate) notes([this](bool cutNotes) { apply(session.duplicateTimeline(cutNotes)); });
    else return false;
    return true;
}
}
