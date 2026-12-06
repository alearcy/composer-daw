#include "ProjectSession.h"
#include "TrackDisable.h"
#include "AudioRecordQueue.h"
#include "SessionRecovery.h"
#include "TrackFilter.h"
#include "ChordPlayback.h"
#include "ChordInput.h"
#include "RandomColours.h"
#include "ArticulationValidation.h"
#include "AudioInputRouting.h"
#include "InputTrimPlugin.h"
#include "MidiChaseState.h"
#include "CountIn.h"
#include "StereoWidthPlugin.h"
#include "PartGainPlugin.h"
#include "ChannelMutePlugin.h"
#include "ParameterAction.h"
#include "RackModulatorNodes.h"
#include <ComposerStyle.h>
#include "AudioInputPermission.h"
#include "PluginWindow.h"
#include "PluginQuarantine.h"
#include "DocumentXml.h"
#include "ProjectPackage.h"
#include "AudioFades.h"
#include <array>
#include <map>
#include <cmath>
#include <tuple>
#include <utility>
#include <stdexcept>
#include <unordered_set>
#include "ProjectSessionHelpers.h"

namespace te = tracktion;
namespace composer
{
// ---------------------------------------------------------------------------
// Marker lanes and markers (D45)
//
// Markers are Tracktion MarkerClips on the edit's one marker track (Tracktion keeps exactly one and
// names it itself), so the composer's lanes are a list on the edit root and each marker carries the
// id of its lane. A point marker is a clip with a nominal one-beat length: Tracktion drops
// zero-length clips when it loads an edit.
// ---------------------------------------------------------------------------

std::vector<marker::Lane> ProjectSession::markerLanes() const
{
    std::vector<marker::Lane> lanes;
    if (!edit) return lanes;
    for (auto child : edit->state.getChildWithName(markerLaneList))
        if (child.hasType(markerLaneItem))
        {
            const auto argb = static_cast<juce::uint32>(static_cast<juce::int64>(child[markerColour]));
            lanes.push_back({ child[markerLaneId].toString(), child[markerLaneName].toString(),
                              argb != 0 ? juce::Colour(argb) : juce::Colour() });
        }
    return lanes;
}

std::vector<marker::Marker> ProjectSession::markers() const
{
    std::vector<marker::Marker> result;
    if (!edit) return result;
    if (auto* track = edit->getMarkerTrack())
        for (auto* item : track->getClips())
            if (auto* found = dynamic_cast<te::MarkerClip*>(item))
            {
                marker::Marker m;
                m.id = found->getMarkerID();
                m.name = found->getName();
                m.lane = found->state[markerLane].toString();
                const auto argb = static_cast<juce::uint32>(static_cast<juce::int64>(found->state[markerColour]));
                m.colour = argb != 0 ? juce::Colour(argb) : juce::Colour();
                const auto time = found->getPosition().time;
                m.start = edit->tempoSequence.toBeats(time.getStart()).inBeats();
                m.range = !static_cast<bool>(found->state[markerPoint]);
                m.end = m.range ? edit->tempoSequence.toBeats(time.getEnd()).inBeats() : m.start;
                m.locked = found->isSyncAbsolute();
                result.push_back(m);
            }
    return marker::sorted(result);
}

std::optional<marker::Marker> ProjectSession::markerById(int id) const
{
    for (const auto& m : markers())
        if (m.id == id) return m;
    return {};
}

te::MarkerClip* ProjectSession::markerClip(int id) const
{
    if (auto* track = edit ? edit->getMarkerTrack() : nullptr)
        for (auto* item : track->getClips())
            if (auto* found = dynamic_cast<te::MarkerClip*>(item); found && found->getMarkerID() == id) return found;
    return nullptr;
}

juce::Result ProjectSession::addMarkerLane(const juce::String& name, juce::String* createdId)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    if (name.trim().isEmpty()) return juce::Result::fail("A marker track needs a name.");
    edit->getUndoManager().beginNewTransaction("Add marker track");
    const auto id = appendMarkerLane(name);
    if (createdId) *createdId = id;
    return juce::Result::ok();
}

juce::String ProjectSession::appendMarkerLane(const juce::String& name)
{
    int highest = 0;
    for (const auto& lane : markerLanes()) highest = std::max(highest, lane.id.retainCharacters("0123456789").getIntValue());
    const auto id = "L" + juce::String(highest + 1);
    auto& undo = edit->getUndoManager();
    auto list = edit->state.getOrCreateChildWithName(markerLaneList, &undo);
    list.appendChild(juce::ValueTree(markerLaneItem, { { markerLaneId, id }, { markerLaneName, name.trim() } }), &undo);
    modified = true;
    return id;
}

juce::Result ProjectSession::renameMarkerLane(const juce::String& lane, const juce::String& name)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    const auto trimmed = name.trim();
    if (trimmed.isEmpty()) return juce::Result::fail("A marker track needs a name.");
    auto item = edit->state.getChildWithName(markerLaneList).getChildWithProperty(markerLaneId, lane);
    if (!item.isValid()) return juce::Result::fail("That marker track no longer exists.");
    if (item[markerLaneName].toString() == trimmed) return juce::Result::ok();
    edit->getUndoManager().beginNewTransaction("Rename marker track");
    item.setProperty(markerLaneName, trimmed, &edit->getUndoManager());
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::setMarkerLaneColour(const juce::String& lane, juce::Colour colour)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    auto item = edit->state.getChildWithName(markerLaneList).getChildWithProperty(markerLaneId, lane);
    if (!item.isValid()) return juce::Result::fail("That marker track no longer exists.");
    const auto argb = colour.isTransparent() ? juce::var() : juce::var(static_cast<juce::int64>(colour.getARGB()));
    if (item[markerColour] == argb) return juce::Result::ok();
    auto& undo = edit->getUndoManager();
    undo.beginNewTransaction(colour.isTransparent() ? "Reset marker track colour" : "Marker track colour");
    if (colour.isTransparent()) item.removeProperty(markerColour, &undo);
    else item.setProperty(markerColour, argb, &undo);
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::moveMarkerLane(const juce::String& lane, int delta)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    auto list = edit->state.getChildWithName(markerLaneList);
    const int index = list.indexOf(list.getChildWithProperty(markerLaneId, lane));
    if (index < 0) return juce::Result::fail("That marker track no longer exists.");
    const int target = std::clamp(index + delta, 0, list.getNumChildren() - 1);
    if (target == index) return juce::Result::ok();
    edit->getUndoManager().beginNewTransaction("Move marker track");
    list.moveChild(index, target, &edit->getUndoManager());
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::removeMarkerLane(const juce::String& lane)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    auto list = edit->state.getChildWithName(markerLaneList);
    auto item = list.getChildWithProperty(markerLaneId, lane);
    if (!item.isValid()) return juce::Result::fail("That marker track no longer exists.");
    auto& undo = edit->getUndoManager();
    undo.beginNewTransaction("Delete marker track");
    for (const auto& m : markers())
        if (m.lane == lane)
            if (auto* found = markerClip(m.id)) found->removeFromParent();
    list.removeChild(item, &undo);
    markerLaneViews.erase(lane);
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::addMarker(const juce::String& lane, double start, double end, bool range, int* createdId)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    if (!std::isfinite(start) || start < 0 || !beatIsReachable(start) || (range && (!std::isfinite(end) || !beatIsReachable(end))))
        return juce::Result::fail("The marker position is outside the project.");
    if (range && end <= start + marker::epsilon) return juce::Result::fail("A range marker must end after it starts.");
    const auto lanes = markerLanes();
    juce::String target = lane.isNotEmpty() ? lane : lanes.empty() ? juce::String() : lanes.front().id;
    if (lane.isNotEmpty() && std::none_of(lanes.begin(), lanes.end(), [&lane](const marker::Lane& l) { return l.id == lane; }))
        return juce::Result::fail("That marker track no longer exists.");
    auto& undo = edit->getUndoManager();
    undo.beginNewTransaction("Add marker");
    if (target.isEmpty()) target = appendMarkerLane("Markers");
    edit->ensureMarkerTrack();
    const int id = marker::firstFreeId(markers());
    const auto span = edit->tempoSequence.toTime(te::BeatRange { te::BeatPosition::fromBeats(start),
        te::BeatPosition::fromBeats(range ? end : start + 1.0) });
    auto* created = dynamic_cast<te::MarkerClip*>(edit->getMarkerTrack()->insertNewClip(te::TrackItem::Type::marker,
        "Marker " + juce::String(id), span, nullptr));
    if (!created) return juce::Result::fail("The marker could not be created.");
    created->setMarkerID(id);
    created->setName("Marker " + juce::String(id));
    created->setSyncType(te::Clip::syncBarsBeats);
    created->state.setProperty(markerLane, target, &undo);
    created->state.setProperty(markerPoint, !range, &undo);
    if (createdId) *createdId = id;
    modified = true;
    return juce::Result::ok();
}

// D113: a copy of `m` at the given beats, with a new id, in the undo step the caller opened.
te::MarkerClip* ProjectSession::placeMarker(const marker::Marker& m, double start, double end)
{
    auto lane = m.lane;
    const auto lanes = markerLanes();
    if (std::none_of(lanes.begin(), lanes.end(), [&lane](const marker::Lane& l) { return l.id == lane; }))
        lane = lanes.empty() ? appendMarkerLane("Markers") : lanes.front().id;
    edit->ensureMarkerTrack();
    const auto id = marker::firstFreeId(markers());
    auto* created = dynamic_cast<te::MarkerClip*>(edit->getMarkerTrack()->insertNewClip(te::TrackItem::Type::marker, m.name,
        edit->tempoSequence.toTime(te::BeatRange { te::BeatPosition::fromBeats(start), te::BeatPosition::fromBeats(m.range ? end : start + 1.0) }),
        nullptr));
    if (created == nullptr) return nullptr;
    auto& undo = edit->getUndoManager();
    created->setMarkerID(id);
    created->setName(m.name);
    created->setSyncType(te::Clip::syncBarsBeats);
    created->state.setProperty(markerLane, lane, &undo);
    created->state.setProperty(markerPoint, !m.range, &undo);
    if (!m.colour.isTransparent()) created->state.setProperty(markerColour, static_cast<juce::int64>(m.colour.getARGB()), &undo);
    modified = true;
    return created;
}

juce::Result ProjectSession::updateMarker(int original, const marker::Marker& changed, const juce::String& undoName)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    if (!markerClip(original)) return juce::Result::fail("That marker no longer exists.");
    if (changed.id < 1) return juce::Result::fail("A marker id must be a positive number.");
    if (changed.id != original && markerClip(changed.id))
        return juce::Result::fail("Marker id " + juce::String(changed.id) + " is already used.");
    return writeMarkers({ { original, changed } }, undoName);
}

juce::Result ProjectSession::updateMarkers(const std::vector<marker::Marker>& changed, const juce::String& undoName)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    std::vector<std::pair<int, marker::Marker>> writes;
    for (const auto& m : changed) writes.push_back({ m.id, m });
    return writeMarkers(writes, undoName);
}

juce::Result ProjectSession::writeMarkers(const std::vector<std::pair<int, marker::Marker>>& writes, const juce::String& undoName)
{
    const auto lanes = markerLanes();
    std::vector<std::pair<te::MarkerClip*, marker::Marker>> targets;
    for (const auto& [original, changed] : writes)
    {
        auto* found = markerClip(original);
        if (!found) return juce::Result::fail("That marker no longer exists.");
        if (changed.name.trim().isEmpty()) return juce::Result::fail("A marker needs a name.");
        if (std::none_of(lanes.begin(), lanes.end(), [&changed](const marker::Lane& l) { return l.id == changed.lane; }))
            return juce::Result::fail("That marker track no longer exists.");
        if (!std::isfinite(changed.start) || changed.start < 0 || !beatIsReachable(changed.start)
            || (changed.range && (!std::isfinite(changed.end) || !beatIsReachable(changed.end))))
            return juce::Result::fail("The marker position is outside the project.");
        if (changed.range && changed.end <= changed.start + marker::epsilon)
            return juce::Result::fail("A range marker must end after it starts.");
        if (const auto before = markerById(original); !before || *before != changed) targets.push_back({ found, changed });
    }
    if (targets.empty()) return juce::Result::ok();
    auto& undo = edit->getUndoManager();
    undo.beginNewTransaction(undoName);
    for (auto& [found, changed] : targets)
    {
        found->setMarkerID(changed.id);
        found->setName(changed.name.trim());
        found->setSyncType(changed.locked ? te::Clip::syncAbsolute : te::Clip::syncBarsBeats);
        found->state.setProperty(markerLane, changed.lane, &undo);
        found->state.setProperty(markerPoint, !changed.range, &undo);
        if (changed.colour.isTransparent()) found->state.removeProperty(markerColour, &undo);
        else found->state.setProperty(markerColour, static_cast<juce::int64>(changed.colour.getARGB()), &undo);
        found->setPosition({ edit->tempoSequence.toTime(te::BeatRange { te::BeatPosition::fromBeats(changed.start),
            te::BeatPosition::fromBeats(changed.range ? changed.end : changed.start + 1.0) }), te::TimeDuration() });
    }
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::removeMarkers(const std::vector<int>& ids)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    std::vector<te::MarkerClip*> doomed;
    for (const auto id : ids)
        if (auto* found = markerClip(id)) doomed.push_back(found);
    if (doomed.empty()) return juce::Result::fail("Select a marker first.");
    edit->getUndoManager().beginNewTransaction(doomed.size() == 1 ? "Delete marker" : "Delete markers");
    for (auto* found : doomed) found->removeFromParent();
    modified = true;
    return juce::Result::ok();
}

int ProjectSession::markerLaneHeight(const juce::String& lane) const
{
    const auto found = markerLaneViews.find(lane);
    return found != markerLaneViews.end() ? found->second.height : marker::defaultHeight;
}
void ProjectSession::setMarkerLaneHeight(const juce::String& lane, int height)
{
    markerLaneViews[lane].height = std::clamp(height, marker::minimumHeight, marker::maximumHeight);
}
bool ProjectSession::markerLaneCollapsed(const juce::String& lane) const
{
    const auto found = markerLaneViews.find(lane);
    return found != markerLaneViews.end() && found->second.collapsed;
}
void ProjectSession::setMarkerLaneCollapsed(const juce::String& lane, bool collapsed)
{
    markerLaneViews[lane].collapsed = collapsed;
}

juce::Result ProjectSession::setLoopToMarkerRange(int id)
{
    const auto found = markerById(id);
    if (!found || !found->range) return juce::Result::fail("Choose a range marker to loop.");
    // D90: the marker sets the loop locators, so the loop stays there until they move or are cleared.
    if (auto result = setLocators(locator::Kind::loop, locator::Range { found->start, found->end }); result.failed()) return result;
    return setLooping(true);
}
namespace
{
const juce::Identifier loopStartId ("composerLoopStart"), loopEndId ("composerLoopEnd"),
    punchInId ("composerPunchIn"), punchOutId ("composerPunchOut"),
    projectStartId ("composerProjectStart"), projectEndId ("composerProjectEnd");
std::optional<composer::locator::Range> storedRange(const juce::ValueTree& state, const juce::Identifier& start, const juce::Identifier& end)
{
    if (!state.hasProperty(start) || !state.hasProperty(end)) return {};
    const composer::locator::Range range { state[start], state[end] };
    return range.valid() ? std::optional(range) : std::nullopt;
}
}
std::optional<locator::Range> ProjectSession::loopLocators() const
{
    return edit ? storedRange(edit->state, loopStartId, loopEndId) : std::nullopt;
}
std::optional<locator::Range> ProjectSession::punchRange() const
{
    return edit ? storedRange(edit->state, punchInId, punchOutId) : std::nullopt;
}
bool ProjectSession::projectEndFollowsContent() const { return !edit || !edit->state.hasProperty(projectEndId); }
locator::Range ProjectSession::projectRange() const
{
    locator::Range range;
    if (!edit) return range;
    range.start = std::max(0.0, static_cast<double>(edit->state.getProperty(projectStartId, 0.0)));
    if (!projectEndFollowsContent()) range.end = edit->state[projectEndId];
    else
    {
        // An empty project has no end, so nothing stops and nothing would render.
        // Asked on every ruler paint and transport tick: the parts' end is read again once the edit has changed.
        const auto contentEnd = [this] {
            double end = 0;
            for (const auto& part : parts()) end = std::max(end, part.start + part.length);
            return end;
        };
        if (!juce::MessageManager::existsAndIsCurrentThread()) range.end = std::max(range.start, contentEnd());
        else
        {
            if (const auto generation = editGeneration(); contentEndRead.first != generation) contentEndRead = { generation, contentEnd() };
            range.end = std::max(range.start, contentEndRead.second);
        }
    }
    return range;
}
juce::Result ProjectSession::setLocatorProperties(std::initializer_list<std::pair<juce::Identifier, juce::var>> values,
                                                  const juce::String& undoName)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    bool changed = false;
    for (const auto& [id, value] : values)
        changed |= value.isVoid() ? edit->state.hasProperty(id) : edit->state[id] != value;
    if (!changed) return juce::Result::ok();
    edit->getUndoManager().beginNewTransaction(undoName);
    for (const auto& [id, value] : values)
    {
        if (value.isVoid()) edit->state.removeProperty(id, &edit->getUndoManager());
        else edit->state.setProperty(id, value, &edit->getUndoManager());
    }
    modified = true;
    if (loopEnabled) applyLoopRange();
    return juce::Result::ok();
}
juce::Result ProjectSession::setLocators(locator::Kind kind, std::optional<locator::Range> range)
{
    if (kind == locator::Kind::project)
    {
        if (!range) return setProjectEnd(std::nullopt);
        if (!range->valid() || !beatIsReachable(range->end)) return juce::Result::fail("The project end must come after its start.");
        return setLocatorProperties({ { projectStartId, range->start }, { projectEndId, range->end } }, "Set project range");
    }
    const bool loop = kind == locator::Kind::loop;
    if (range && (!range->valid() || !beatIsReachable(range->end)))
        return juce::Result::fail(loop ? "The loop end must come after its start." : "Punch out must come after punch in.");
    const auto& startId = loop ? loopStartId : punchInId;
    const auto& endId = loop ? loopEndId : punchOutId;
    return setLocatorProperties({ { startId, range ? juce::var(range->start) : juce::var() },
                                  { endId, range ? juce::var(range->end) : juce::var() } },
                                range ? (loop ? "Set loop" : "Set punch") : (loop ? "Clear loop" : "Clear punch"));
}
juce::Result ProjectSession::setProjectStart(double beat)
{
    const auto range = projectRange();
    // A start past the content end is refused; an empty project accepts any start.
    if (!beatIsReachable(beat) || (range.end > range.start && beat >= range.end))
        return juce::Result::fail("The project start must come before its end.");
    return setLocatorProperties({ { projectStartId, beat } }, "Set project start");
}
juce::Result ProjectSession::setProjectEnd(std::optional<double> beat)
{
    if (beat && (!beatIsReachable(*beat) || *beat <= projectRange().start))
        return juce::Result::fail("The project end must come after its start.");
    return setLocatorProperties({ { projectEndId, beat ? juce::var(*beat) : juce::var() } },
                                beat ? "Set project end" : "Project end follows content");
}
bool ProjectSession::stopAtProjectEnd()
{
    // D53: playlist playback ends after its last entry, not at the project end.
    if (!stopAtEnd || !edit || !isPlaying() || isRecording() || isLooping() || playlistOn) return false;
    const auto end = projectRange();
    if (!(end.end > end.start) || positionInBeats() < end.end) return false;
    stop();
    moveTransport(end.end);
    return true;
}
void ProjectSession::applyPunch()
{
    const auto range = *takePunch;
    takePunch.reset();
    auto* track = resolveTrack(recordingTrack);
    if (!track) return;
    // Joins the take's transaction: Stop has just committed it, and no other step has begun since.
    auto& undo = edit->getUndoManager();
    const auto existed = [](const std::vector<juce::ValueTree>& list, const juce::ValueTree& item)
    { return std::find(list.begin(), list.end(), item) != list.end(); };
    const auto in = edit->tempoSequence.toTime(te::BeatPosition::fromBeats(range.start));
    const auto out = edit->tempoSequence.toTime(te::BeatPosition::fromBeats(range.end));
    // A copy: removing an emptied part edits the track's own list.
    for (auto* item : juce::Array<te::Clip*>(track->getClips()))
        if (auto* midi = dynamic_cast<te::MidiClip*>(item))
        {
            const auto origin = midi->getContentStartBeat().inBeats();
            auto& sequence = midi->getSequence();
            for (auto* note : juce::Array<te::MidiNote*>(sequence.getNotes()))
            {
                if (existed(notesBeforeTake, note->state)) continue;
                const auto start = origin + note->getStartBeat().inBeats();
                if (start < range.start - 1.0e-9 || start >= range.end - 1.0e-9) sequence.removeNote(*note, &undo);
                else if (start + note->getLengthBeats().inBeats() > range.end)
                    note->setStartAndLength(note->getStartBeat(), te::BeatDuration::fromBeats(range.end - start), &undo);
            }
            // A part the take created keeps only the punch zone, or goes when nothing was punched in.
            if (existed(partsBeforeTake, midi->state)) continue;
            if (sequence.isEmpty()) { midi->removeFromParent(); continue; }
            // Like D37: move the bounds and shift the notes by the same amount, so the part keeps its
            // offset and every note keeps its absolute beat. A synced setStart would hide the trim in
            // the offset, which the editor and the previews do not read.
            const auto position = midi->getPosition();
            const auto start = std::max(position.getStart(), in), end = std::min(position.getEnd(), out);
            if (start == position.getStart() && end == position.getEnd()) continue;
            const auto contentStart = midi->getContentStartBeat().inBeats();
            midi->setPosition({ { start, end }, position.offset });
            const auto shift = edit->tempoSequence.toBeats(position.getStart()).inBeats() - edit->tempoSequence.toBeats(start).inBeats();
            if (std::abs(shift) > 1.0e-9) sequence.moveAllBeatPositions(te::BeatDuration::fromBeats(shift), &undo);
            takes::shift(midi->state, shift, &undo);
            moveRegionAutomation(*midi, contentStart - midi->getContentStartBeat().inBeats(), true, undo);
        }
}
}
