#include "ProjectSession.h"
#include "AppClipboard.h"

// D113: the timeline selection and the edits that act on it. Message thread only. Everything that holds time moves
// together: parts, markers, chords, scale changes, transposition, tempo, meter, automation, arrangement blocks and
// the locators. The parts reuse the D112 capture and placement; the rest is read in beats before the tempo map is
// written and written back against the new one.
namespace composer
{
namespace te = tracktion;

namespace
{
constexpr double tick = 1.0 / 960.0;
using Pieces = std::vector<std::pair<double, double>>;
double beatOf(te::Edit& edit, te::TimePosition time) { return edit.tempoSequence.toBeats(time).inBeats(); }
te::TimePosition timeOf(te::Edit& edit, double beat) { return edit.tempoSequence.toTime(te::BeatPosition::fromBeats(beat)); }
std::vector<juce::ValueTree> identities(const std::vector<te::Clip*>& clips)
{
    std::vector<juce::ValueTree> result;
    for (auto* c : clips) result.push_back(c->state);
    return result;
}
std::vector<range::CurvePoint> pointsOf(te::Edit& edit, te::AutomationCurve& curve)
{
    std::vector<range::CurvePoint> points;
    for (int i = 0; i < curve.getNumPoints(); ++i)
        points.push_back({ te::toBeats(curve.getPointPosition(i), edit.tempoSequence).inBeats(), curve.getPointValue(i), curve.getPointCurve(i) });
    return points;
}
void writePoints(te::Edit& edit, te::AutomationCurve& curve, const std::vector<range::CurvePoint>& points)
{
    auto& undo = edit.getUndoManager();
    curve.clear(&undo);
    for (const auto& point : points) curve.addPoint(te::EditPosition(timeOf(edit, point.beat)), point.value, point.bend, &undo);
}
}

std::optional<range::Selection> ProjectSession::timelineSelection() const
{
    if (!rangeSelected || !rangeSelected->timeline || !partSelection.empty()) return std::nullopt;
    return rangeSelected;
}

void ProjectSession::selectTimeline(double start, double end)
{
    if (!std::isfinite(start) || !std::isfinite(end)) return;
    range::Selection selection;
    selection.timeline = true;
    selection.start = std::max(0.0, std::min(start, end));
    selection.end = std::max(0.0, std::max(start, end));
    takeInEditor.reset();
    partSelection.clear();
    activeAudioPart = {};
    rangeSelected = selection;
}

std::vector<juce::ValueTree> ProjectSession::clipTracks() const
{
    std::vector<juce::ValueTree> result;
    for (auto* track : channelTracks(*edit))
        if (trackRole::acceptsClips(trackRole::read(track->state))) result.push_back(track->state);
    return result;
}

bool ProjectSession::timelineCrossesNotes() const
{
    const auto selection = timelineSelection();
    return selection && splitCrossesNotes(identities(partsAcross({}, selection->start - 1.0, selection->end + 1.0)), { selection->start, selection->end });
}

bool ProjectSession::pasteTimelineCrossesNotes(double at) const
{
    return host->clipboard->timeline && splitCrossesNotes(identities(partsAcross({}, at - 1.0, at + 1.0)), { at });
}

juce::Result ProjectSession::splitTimeline(bool cutNotes)
{
    const auto selection = timelineSelection();
    if (!selection) return juce::Result::fail("Select part of the timeline first.");
    if (auto refused = rangeRefusal({}); refused.failed()) return refused;
    return splitAcross({}, { selection->start, selection->end }, cutNotes);
}

juce::Result ProjectSession::copyTimeline(bool cutNotes)
{
    const auto selection = timelineSelection();
    if (!selection || selection->cursor()) return juce::Result::fail("Select part of the timeline first.");
    auto copied = captureTimeline(selection->start, selection->end, cutNotes);
    auto& clipboard = *host->clipboard;
    clipboard.part.reset();
    clipboard.partArticulations.reset();
    clipboard.range.reset();
    clipboard.timeline = std::move(copied);
    return juce::Result::ok();
}

bool ProjectSession::canPasteTimeline() const { return host->clipboard->timeline.has_value(); }

juce::Result ProjectSession::deleteTimeline(bool cutNotes)
{
    const auto selection = timelineSelection();
    if (!selection) return juce::Result::fail("Select part of the timeline first.");
    if (auto refused = rangeRefusal({}); refused.failed()) return refused;
    return inOneStep("Delete timeline", [&] { return removeTimelineContent(selection->start, selection->end, cutNotes); });
}

juce::Result ProjectSession::deleteTimelineAndCloseGap(bool cutNotes)
{
    const auto selection = timelineSelection();
    if (!selection) return juce::Result::fail("Select part of the timeline first.");
    if (auto refused = rangeRefusal({}); refused.failed()) return refused;
    const auto result = inOneStep("Delete timeline and close gap", [&]
    {
        if (auto cleared = removeTimelineContent(selection->start, selection->end, cutNotes); cleared.failed()) return cleared;
        return shiftProject({ selection->start, selection->length(), false });
    });
    if (result.wasOk()) clearRange(); // the time is gone, and the selection with it
    return result;
}

juce::Result ProjectSession::duplicateTimeline(bool cutNotes)
{
    const auto selection = timelineSelection();
    if (!selection) return juce::Result::fail("Select part of the timeline first.");
    if (auto refused = rangeRefusal({}); refused.failed()) return refused;
    const auto start = selection->start, end = selection->end, length = selection->length();
    double contentEnd = end;
    for (auto* c : partsAcross({}, 0.0, std::numeric_limits<double>::max())) contentEnd = std::max(contentEnd, beatOf(*edit, c->getPosition().time.getEnd()));
    if (!beatIsReachable(contentEnd + length)) return juce::Result::fail("The copy exceeds the project limit.");
    const auto result = inOneStep("Duplicate timeline", [&]
    {
        if (auto split = splitAcross({}, { start, end }, cutNotes); split.failed()) return split;
        return placeTimeline(captureTimeline(start, end, cutNotes), end, cutNotes);
    });
    if (result.wasOk()) selectTimeline(end, end + length);
    return result;
}

juce::Result ProjectSession::pasteTimeline(double at, bool cutNotes)
{
    const auto& copied = host->clipboard->timeline;
    if (!copied) return juce::Result::fail("Copy part of the timeline first.");
    if (copied->project != static_cast<const void*>(edit.get())) return juce::Result::fail("This copy comes from another project.");
    for (const auto& track : copied->tracks)
        if (resolveTrack(track) == nullptr) return juce::Result::fail("A track of this copy no longer exists.");
    if (!std::isfinite(at) || !beatIsReachable(at)) return juce::Result::fail("The playhead is outside the project.");
    if (auto refused = rangeRefusal({}); refused.failed()) return refused;
    double contentEnd = at;
    for (auto* c : partsAcross({}, 0.0, std::numeric_limits<double>::max())) contentEnd = std::max(contentEnd, beatOf(*edit, c->getPosition().time.getEnd()));
    if (!beatIsReachable(contentEnd + copied->length)) return juce::Result::fail("The copy exceeds the project limit.");
    const auto snapshot = *copied;
    const auto result = inOneStep("Paste timeline", [&] { return placeTimeline(snapshot, at, cutNotes); });
    if (result.wasOk()) selectTimeline(at, at + snapshot.length);
    return result;
}

AppClipboard::Timeline ProjectSession::captureTimeline(double start, double end, bool cutNotes) const
{
    constexpr auto eps = range::epsilon;
    AppClipboard::Timeline copy;
    copy.project = edit.get();
    copy.length = end - start;
    copy.tracks = clipTracks();
    copy.parts = captureRange(copy.tracks, start, end, cutNotes);
    // Markers locked to timecode never move, so they are not copied.
    for (auto m : markers())
    {
        if (m.locked) continue;
        if (!m.range)
        {
            if (m.start < start - eps || m.start >= end - eps) continue;
            m.start = m.end = m.start - start;
        }
        else
        {
            const auto a = std::max(start, m.start), b = std::min(end, m.end);
            if (b - a < eps) continue;
            m.start = a - start;
            m.end = b - start;
        }
        copy.markers.push_back(m);
    }
    for (auto e : chords())
    {
        const auto a = std::max(start, e.start), b = std::min(end, e.end);
        if (b - a < eps) continue;
        e.start = a - start;
        e.end = b - start;
        copy.chords.push_back(e);
    }
    const auto scales = scaleChanges();
    copy.scales = range::eventsWithin<chord::ScaleEvent>(scales, &chord::ScaleEvent::start, { 0, 0, chord::scaleAt(scales, start) }, start, end);
    const auto shifts = transpositions();
    copy.transpositions = range::eventsWithin<transpose::Event>(shifts, &transpose::Event::start, { 0, 0, transpose::offsetAt(shifts, start) }, start, end);
    copy.tempo = range::tempoWithin(tempoPoints(), start, end);
    const auto signatures = timeSignatures();
    const auto* inForce = meter::changeAt(signatures, start);
    copy.meters = range::eventsWithin<meter::Change>(signatures, &meter::Change::startBeat,
        { 0, inForce != nullptr ? inForce->numerator : 4, inForce != nullptr ? inForce->denominator : 4 }, start, end);
    for (auto b : arrangementBlocks())
    {
        const auto a = std::max(start, b.start), z = std::min(end, b.end);
        if (z - a < eps) continue;
        b.start = a - start;
        b.end = z - start;
        copy.blocks.push_back(b);
    }
    for (auto* parameter : edit->getAllAutomatableParams(true))
    {
        auto* plugin = parameter->getPlugin();
        if (plugin == nullptr || !parameter->hasAutomationPoints()) continue;
        auto& curve = parameter->getCurve();
        const auto valueAt = [&](double beat) { return curve.getValueAt(te::EditPosition(timeOf(*edit, beat)), parameter->getCurrentBaseValue()); };
        AppClipboard::TimelineCurve captured { plugin->itemID.toString(), parameter->paramID, {} };
        captured.points.push_back({ 0.0, valueAt(start), 0.0f });
        for (const auto& p : pointsOf(*edit, curve))
            if (p.beat > start + eps && p.beat < end - eps) captured.points.push_back({ p.beat - start, p.value, p.bend });
        captured.points.push_back({ end - start, valueAt(end), 0.0f });
        copy.automation.push_back(std::move(captured));
    }
    return copy;
}

// Delete: what is inside leaves, the time stays. Tempo, meter, scale changes, transposition and automation stay too.
juce::Result ProjectSession::removeTimelineContent(double from, double to, bool cutNotes)
{
    if (auto cleared = clearAcross({}, from, to, cutNotes); cleared.failed()) return cleared;
    constexpr auto eps = range::epsilon;
    for (const auto& m : markers())
    {
        auto* found = markerClip(m.id);
        if (m.locked || found == nullptr) continue;
        if (!m.range)
        {
            if (m.start >= from - eps && m.start < to - eps) found->removeFromParent();
            continue;
        }
        const auto left = range::outside(m.start, m.end, from, to);
        if (left.empty()) { found->removeFromParent(); continue; }
        if (std::abs(left.front().first - m.start) > eps || std::abs(left.front().second - m.end) > eps)
            found->setPosition({ { timeOf(*edit, left.front().first), timeOf(*edit, left.front().second) }, te::TimeDuration() });
        if (left.size() > 1) placeMarker(m, left[1].first, left[1].second);
    }
    clearChordTime(from, to);
    reshapeBlocks([&](double start, double end) { return range::outside(start, end, from, to); });
    refreshChordPlayback();
    restoreSelection();
    modified = true;
    return juce::Result::ok();
}

void ProjectSession::reshapeBlocks(const std::function<Pieces(double, double)>& pieces)
{
    auto list = arrangementList(false);
    if (!list.isValid()) return;
    auto& undo = edit->getUndoManager();
    int fresh = nextBlockId();
    for (int i = list.getNumChildren(); --i >= 0;)
    {
        auto block = list.getChild(i);
        if (!block.hasType(arrangementTrack::block)) continue;
        const auto parts = pieces(block[arrangementTrack::start], block[arrangementTrack::end]);
        if (parts.empty()) { list.removeChild(i, &undo); continue; }
        for (size_t p = 1; p < parts.size(); ++p)
        {
            auto piece = block.createCopy();
            piece.setProperty(arrangementTrack::id, fresh++, nullptr);
            piece.setProperty(arrangementTrack::start, parts[p].first, nullptr);
            piece.setProperty(arrangementTrack::end, parts[p].second, nullptr);
            list.addChild(piece, -1, &undo);
        }
        block.setProperty(arrangementTrack::start, parts[0].first, &undo);
        block.setProperty(arrangementTrack::end, parts[0].second, &undo);
    }
    // A removed block leaves the playlist too: its id may be used again.
    juce::StringArray entries;
    for (const auto id : playlist()) entries.add(juce::String(id));
    if (list.hasProperty(arrangementTrack::playlist))
        list.setProperty(arrangementTrack::playlist, entries.joinIntoString(" "), &undo);
}

// Removes or inserts time in the whole project. Every part is wholly before or after the edit: the callers split what
// crossed it. A `slot` writes the copy's tempo and meter into the time an insert opens, in the same pass, because the
// tempo map must be final before anything is placed against it.
juce::Result ProjectSession::shiftProject(const range::TimeEdit& time, const TimelineSlot* slot)
{
    auto& undo = edit->getUndoManager();
    // Everything is read in beats before the tempo map changes, then written against the new one.
    struct Placed { te::Clip* clip; double start, end; te::ClipPosition position; bool audio; };
    std::vector<Placed> clips;
    for (auto* c : partsAcross({}, -1.0, std::numeric_limits<double>::max()))
        clips.push_back({ c, beatOf(*edit, c->getPosition().time.getStart()), beatOf(*edit, c->getPosition().time.getEnd()), c->getPosition(),
                          dynamic_cast<te::WaveAudioClip*>(c) != nullptr });
    struct MarkerAt { marker::Marker marker; te::TimeRange time; };
    std::vector<MarkerAt> keptMarkers;
    for (const auto& m : markers())
        if (auto* found = markerClip(m.id)) keptMarkers.push_back({ m, found->getPosition().time });
    struct Curve { te::AutomatableParameter* parameter; std::vector<range::CurvePoint> points, moved; };
    std::vector<Curve> curves;
    for (auto* parameter : edit->getAllAutomatableParams(true))
    {
        if (!parameter->hasAutomationPoints()) continue;
        auto& curve = parameter->getCurve();
        Curve entry { parameter, pointsOf(*edit, curve), {} };
        entry.moved = range::curve(entry.points, [&](double beat)
        { return curve.getValueAt(te::EditPosition(timeOf(*edit, beat)), parameter->getCurrentBaseValue()); }, time);
        curves.push_back(std::move(entry));
    }
    const auto loop = loopLocators(), punch = punchRange();
    const auto project = projectRange();
    const bool endFollows = projectEndFollowsContent();

    const auto tempo = tempoPoints();
    auto newTempo = range::tempoMap(tempo, time);
    if (slot != nullptr) newTempo = range::tempoSlot(newTempo, slot->copy.tempo, tempo, slot->at, time.length);
    const bool tempoChanged = newTempo != tempo;
    if (tempoChanged) writeTempoMap(newTempo);
    const auto meters = timeSignatures();
    auto newMeters = range::events(meters, &meter::Change::startBeat, time);
    if (slot != nullptr)
    {
        const auto* held = meter::changeAt(meters, slot->at);
        newMeters = range::slot<meter::Change>(newMeters, &meter::Change::startBeat, slot->copy.meters,
            { slot->at, held != nullptr ? held->numerator : 4, held != nullptr ? held->denominator : 4 }, slot->at, time.length,
            [](const meter::Change& a, const meter::Change& b) { return a.numerator == b.numerator && a.denominator == b.denominator; },
            [](meter::Change&) {});
    }
    newMeters = range::barLines(newMeters, time.at);
    if (!std::equal(meters.begin(), meters.end(), newMeters.begin(), newMeters.end(), [](const meter::Change& a, const meter::Change& b)
        { return std::abs(a.startBeat - b.startBeat) < range::epsilon && a.numerator == b.numerator && a.denominator == b.denominator; })
        && !writeTimeSignatures(newMeters))
        return juce::Result::fail("The time signatures could not be moved.");

    const auto boundary = time.insert ? time.at : time.end();
    const auto delta = time.insert ? time.length : -time.length;
    for (const auto& item : clips)
    {
        const bool moves = item.start >= boundary - tick;
        const auto start = moves ? std::max(0.0, item.start + delta) : item.start;
        const auto from = timeOf(*edit, start);
        // D05: an audio part keeps its length in seconds, a MIDI part its length in beats.
        const auto to = item.audio ? from + item.position.getLength() : timeOf(*edit, start + item.end - item.start);
        const te::ClipPosition position { { from, to }, item.position.getOffset() };
        if (item.clip->getPosition().time != position.time || item.clip->getPosition().offset != position.offset)
            item.clip->setPosition(position);
    }
    std::vector<std::pair<marker::Marker, std::pair<double, double>>> extras; // the later piece of a split marker
    for (const auto& [m, was] : keptMarkers)
    {
        auto* found = markerClip(m.id);
        if (found == nullptr) continue;
        te::TimeRange target = was; // timecode-locked markers keep their time
        if (!m.locked)
        {
            Pieces moved;
            if (m.range) moved = range::pieces(m.start, m.end, time);
            else if (!time.removes(m.start)) moved = { { time.moved(m.start), time.moved(m.start) + 1.0 } };
            if (moved.empty()) { found->removeFromParent(); continue; }
            target = { timeOf(*edit, moved.front().first), timeOf(*edit, moved.front().second) };
            if (moved.size() > 1) extras.push_back({ m, moved[1] });
        }
        if (found->getPosition().time != target) found->setPosition({ target, te::TimeDuration() });
    }
    for (const auto& [m, piece] : extras) placeMarker(m, piece.first, piece.second);
    for (const auto& entry : curves)
    {
        if (!tempoChanged && entry.moved == entry.points) continue;
        writePoints(*edit, entry.parameter->getCurve(), entry.moved);
    }
    shiftChordTime(time);
    if (const auto events = transpositions(); !events.empty())
        if (auto moved = range::events(events, &transpose::Event::start, time); moved != events) storeTranspositions(std::move(moved));
    reshapeBlocks([&](double start, double end) { return range::pieces(start, end, time); });
    const auto locators = [&](locator::Kind kind, const std::optional<locator::Range>& was)
    {
        if (!was) return juce::Result::ok();
        const auto moved = range::span(was->start, was->end, time);
        return setLocators(kind, moved ? std::optional(locator::Range { moved->first, moved->second }) : std::nullopt);
    };
    if (auto result = locators(locator::Kind::loop, loop); result.failed()) return result;
    if (auto result = locators(locator::Kind::punch, punch); result.failed()) return result;
    if (!endFollows)
    {
        if (auto result = locators(locator::Kind::project, project); result.failed()) return result;
    }
    else if (const auto start = time.moved(project.start); start != project.start)
        setProjectStart(start); // refused, and left as it is, when no content follows it
    refreshChordPlayback();
    if (loopEnabled) applyLoopRange();
    reconcileCrossfades(); // D70
    reconcileAra();
    restoreSelection();
    modified = true;
    return juce::Result::ok();
}

// Opens `copy.length` beats at `at` and writes the copy into them. Nothing is overwritten.
juce::Result ProjectSession::placeTimeline(const AppClipboard::Timeline& copy, double at, bool cutNotes)
{
    const auto length = copy.length;
    const auto scaleBefore = chord::scaleAt(scaleChanges(), at);
    const auto shiftsBefore = transpositions();
    const auto offsetBefore = transpose::offsetAt(shiftsBefore, at);
    if (auto split = splitAcross({}, { at }, cutNotes); split.failed()) return split;
    const TimelineSlot slot { copy, at };
    if (auto shifted = shiftProject({ at, length, true }, &slot); shifted.failed()) return shifted;
    if (!copy.parts.parts.empty())
        if (auto placed = placeRange(copy.parts, copy.tracks, at, copy.parts.cutNotes); placed.failed()) return placed;
    for (const auto& m : copy.markers)
        if (placeMarker(m, at + m.start, at + m.end) == nullptr) return juce::Result::fail("A marker could not be copied.");
    placeChordTime(copy.chords, copy.scales, at, length, scaleBefore);
    {
        const auto current = transpositions();
        int fresh = 1;
        for (const auto& e : current) fresh = std::max(fresh, e.id + 1);
        auto result = range::slot<transpose::Event>(current, &transpose::Event::start, copy.transpositions, { 0, at, offsetBefore }, at, length,
            [](const transpose::Event& a, const transpose::Event& b) { return a.semitones == b.semitones; },
            [&](transpose::Event& e) { e.id = fresh++; });
        if (result != current) storeTranspositions(std::move(result));
    }
    if (!copy.blocks.empty())
    {
        auto list = arrangementList(true);
        auto& undo = edit->getUndoManager();
        int fresh = nextBlockId();
        for (const auto& b : copy.blocks)
        {
            juce::ValueTree block(arrangementTrack::block);
            block.setProperty(arrangementTrack::id, fresh++, nullptr);
            block.setProperty(arrangementTrack::name, b.name, nullptr);
            if (!b.colour.isTransparent()) block.setProperty(arrangementTrack::colour, static_cast<juce::int64>(b.colour.getARGB()), nullptr);
            block.setProperty(arrangementTrack::start, at + b.start, nullptr);
            block.setProperty(arrangementTrack::end, at + b.end, nullptr);
            list.addChild(block, -1, &undo);
        }
        list.setProperty(arrangementTrack::shown, true, nullptr);
    }
    // Automation: the copied points fill the slot; what the insert held there is replaced, what follows is kept.
    const auto end = at + length;
    for (const auto& copied : copy.automation)
    {
        te::AutomatableParameter* found = nullptr;
        for (auto* parameter : edit->getAllAutomatableParams(true))
            if (auto* plugin = parameter->getPlugin(); plugin != nullptr && plugin->itemID.toString() == copied.plugin && parameter->paramID == copied.parameter)
                found = parameter;
        if (found == nullptr) continue;
        auto& curve = found->getCurve();
        const auto points = pointsOf(*edit, curve);
        std::vector<range::CurvePoint> result;
        for (const auto& p : points)
            if (p.beat < at - range::epsilon) result.push_back(p);
        const auto held = std::find_if(points.begin(), points.end(), [&](const auto& p) { return std::abs(p.beat - at) < range::epsilon; });
        if (held != points.end()) result.push_back({ at, held->value, 0.0f });
        else if (points.empty()) result.push_back({ at, found->getCurrentBaseValue(), 0.0f });
        for (auto p : copied.points) { p.beat += at; result.push_back(p); }
        if (points.empty()) result.push_back({ end, found->getCurrentBaseValue(), 0.0f });
        for (const auto& p : points)
            if (p.beat > end - range::epsilon) result.push_back(p);
        writePoints(*edit, curve, result);
    }
    refreshChordPlayback();
    if (loopEnabled) applyLoopRange();
    reconcileCrossfades(); // D70
    reconcileAra();
    restoreSelection();
    modified = true;
    return juce::Result::ok();
}

bool ProjectSession::writeTimeSignatures(const std::vector<meter::Change>& map)
{
    auto& sequence = edit->tempoSequence;
    const AudioTimeLock audioLock(*edit); // D05: audio parts stay in real time
    for (int i = sequence.getNumTimeSigs(); --i > 0;) sequence.removeTimeSig(i);
    for (size_t i = 0; i < map.size(); ++i)
    {
        auto setting = i == 0 ? te::TimeSigSetting::Ptr(sequence.getTimeSig(0))
                              : sequence.insertTimeSig(te::BeatPosition::fromBeats(std::ceil(map[i].startBeat - range::epsilon)));
        if (setting == nullptr) return false;
        setting->numerator = map[i].numerator;
        setting->denominator = map[i].denominator;
    }
    modified = true;
    return true;
}
}
