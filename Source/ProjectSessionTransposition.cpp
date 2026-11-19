#include "ProjectSession.h"
#include "ProjectPackage.h"

// D78: the global transposition lane's model (events on the edit state, under the edit's undo manager), the
// per-track Follow flag, the snapshots the playback nodes read, the pitch curve of audio parts and the written
// pitch of a take recorded under an offset. Message thread only.
namespace composer
{
namespace te = tracktion;

namespace
{
const juce::Identifier listId ("COMPOSERTRANSPOSE"), eventItem ("T"), idProperty ("id"), startProperty ("start"),
    semitonesProperty ("semitones");
// On a track state, or a folder definition: present (true) when it plays as written.
const juce::Identifier excludedProperty ("composerTransposeExcluded");

int firstFreeId(const std::vector<transpose::Event>& events)
{
    int id = 1;
    for (const auto& e : events) id = std::max(id, e.id + 1);
    return id;
}

// One event per start: later entries win over earlier ones at the same start.
std::vector<transpose::Event> merged(std::vector<transpose::Event> events)
{
    std::vector<transpose::Event> result;
    for (auto it = events.rbegin(); it != events.rend(); ++it)
        if (std::none_of(result.begin(), result.end(), [&](const transpose::Event& kept) { return std::abs(kept.start - it->start) < chord::epsilon; }))
            result.push_back(*it);
    transpose::sort(result);
    return result;
}
}

juce::ValueTree ProjectSession::transpositionList(bool create)
{
    if (!edit) return {};
    return create ? edit->state.getOrCreateChildWithName(listId, &edit->getUndoManager()) : edit->state.getChildWithName(listId);
}

std::vector<transpose::Event> ProjectSession::transpositions() const
{
    std::vector<transpose::Event> result;
    if (!edit) return result;
    for (const auto& item : edit->state.getChildWithName(listId))
    {
        if (!item.hasType(eventItem)) continue;
        transpose::Event e { static_cast<int>(item[idProperty]), item[startProperty],
                             transpose::clampSemitones(static_cast<int>(item[semitonesProperty])) };
        if (e.id <= 0 || !std::isfinite(e.start) || e.start < 0) continue;
        result.push_back(e);
    }
    transpose::sort(result);
    return result;
}

int ProjectSession::transpositionAt(double beat) const { return transpose::offsetAt(transpositions(), beat); }

// Writes the whole lane in place of the stored events. The caller opened the undo step.
void ProjectSession::storeTranspositions(std::vector<transpose::Event> events)
{
    auto& undo = edit->getUndoManager();
    auto list = transpositionList(true);
    for (int i = list.getNumChildren(); --i >= 0;) list.removeChild(i, &undo);
    for (const auto& e : merged(std::move(events)))
        list.appendChild(juce::ValueTree(eventItem, { { idProperty, e.id }, { startProperty, e.start },
                                                      { semitonesProperty, transpose::clampSemitones(e.semitones) } }), &undo);
    modified = true;
    refreshTransposition();
}

juce::Result ProjectSession::addTransposition(double start, int semitones, int* createdId)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    if (!std::isfinite(start) || start < 0) return juce::Result::fail("A transposition needs a position.");
    auto events = transpositions();
    int id = firstFreeId(events);
    for (const auto& e : events)
        if (std::abs(e.start - start) < chord::epsilon) id = e.id; // replaces that event, keeping its id
    std::erase_if(events, [&](const transpose::Event& e) { return e.id == id; });
    events.push_back({ id, start, transpose::clampSemitones(semitones) });
    edit->getUndoManager().beginNewTransaction("Add transposition");
    storeTranspositions(std::move(events));
    if (createdId) *createdId = id;
    return juce::Result::ok();
}

juce::Result ProjectSession::updateTranspositions(const std::vector<transpose::Event>& changed, const juce::String& undoName)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    if (changed.empty()) return juce::Result::ok();
    for (const auto& e : changed)
        if (e.id <= 0 || !std::isfinite(e.start) || e.start < 0) return juce::Result::fail("A transposition needs a position.");
    auto events = transpositions();
    std::erase_if(events, [&](const transpose::Event& e)
    { return std::any_of(changed.begin(), changed.end(), [&](const transpose::Event& c) { return c.id == e.id; }); });
    for (const auto& c : changed) events.push_back(c); // after the others: a moved event wins at its new start
    if (merged(events) == transpositions()) return juce::Result::ok();
    edit->getUndoManager().beginNewTransaction(undoName);
    storeTranspositions(std::move(events));
    return juce::Result::ok();
}

juce::Result ProjectSession::removeTranspositions(const std::vector<int>& ids)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    auto events = transpositions();
    const auto before = events.size();
    std::erase_if(events, [&](const transpose::Event& e) { return std::find(ids.begin(), ids.end(), e.id) != ids.end(); });
    if (events.size() == before) return juce::Result::fail("Select a transposition event first.");
    edit->getUndoManager().beginNewTransaction(ids.size() == 1 ? "Delete transposition" : "Delete transpositions");
    storeTranspositions(std::move(events));
    return juce::Result::ok();
}

juce::Result ProjectSession::resetTransposition()
{
    if (!edit) return juce::Result::fail("No composition is open.");
    if (transpositions().empty()) return juce::Result::fail("There is no transposition to reset.");
    edit->getUndoManager().beginNewTransaction("Reset transposition");
    storeTranspositions({});
    return juce::Result::ok();
}

juce::Result ProjectSession::nudgeTranspositions(const std::vector<int>& ids, int delta, double beat)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    auto events = transpositions();
    std::vector<int> targets = ids;
    if (targets.empty())
    {
        for (const auto& e : events)
            if (e.start <= beat + chord::epsilon) targets = { e.id };
        if (targets.empty())
        {
            const int id = firstFreeId(events);
            events.push_back({ id, 0.0, 0 });
            targets = { id };
        }
    }
    bool changed = false;
    for (auto& e : events)
        if (std::find(targets.begin(), targets.end(), e.id) != targets.end())
        {
            const int next = transpose::clampSemitones(e.semitones + delta);
            changed = changed || next != e.semitones;
            e.semitones = next;
        }
    if (!changed) return juce::Result::fail(delta > 0 ? "The transposition is already at +12." : juce::String::fromUTF8("The transposition is already at \xe2\x88\x92" "12."));
    edit->getUndoManager().beginNewTransaction(delta > 0 ? "Transpose up" : "Transpose down");
    storeTranspositions(std::move(events));
    return juce::Result::ok();
}

bool ProjectSession::ownFollowsTransposition(const juce::ValueTree& track) const
{
    return !static_cast<bool>(track.getProperty(excludedProperty, false));
}

bool ProjectSession::ownFolderFollowsTransposition(const juce::String& folder) const
{
    return !static_cast<bool>(findFolderTree(folder).getProperty(excludedProperty, false));
}

bool ProjectSession::folderFollowsTransposition(const juce::String& folder) const
{
    // Bounded walk up the folder chain: a malformed file can never loop.
    auto id = folder;
    for (int depth = 0; id.isNotEmpty() && depth < 64; ++depth)
    {
        const auto definition = findFolderTree(id);
        if (!definition.isValid()) break;
        if (static_cast<bool>(definition.getProperty(excludedProperty, false))) return false;
        id = definition[trackFolder::parent].toString();
    }
    return true;
}

bool ProjectSession::followsTransposition(const juce::ValueTree& track) const
{
    return ownFollowsTransposition(track) && folderFollowsTransposition(trackFolder(track));
}

juce::Result ProjectSession::setFollowsTransposition(const std::vector<juce::ValueTree>& tracks, const std::vector<juce::String>& folders,
                                                     bool follows)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    std::vector<juce::ValueTree> states;
    for (const auto& identity : tracks)
        if (auto* track = resolveTrack(identity); track && (trackKind::isMidi(track->state) || trackKind::isAudio(track->state)))
            states.push_back(track->state);
    for (const auto& id : folders)
        if (auto definition = findFolderTree(id); definition.isValid()) states.push_back(definition);
    if (states.empty()) return juce::Result::fail("Select a MIDI or audio track.");
    auto& undo = edit->getUndoManager();
    undo.beginNewTransaction(follows ? "Follow global transposition" : "Play as written");
    for (auto& state : states)
    {
        if (follows) state.removeProperty(excludedProperty, &undo);
        else state.setProperty(excludedProperty, true, &undo);
    }
    modified = true;
    refreshTransposition();
    return juce::Result::ok();
}

int ProjectSession::transpositionFor(const juce::ValueTree& track, double beat) const
{
    return followsTransposition(track) ? transpositionAt(beat) : 0;
}

int ProjectSession::notesOutOfTranspositionRange(double from, double to) const
{
    if (!edit) return 0;
    const auto events = transpositions();
    if (!transpose::anyNonZero(events)) return 0;
    int count = 0;
    for (auto* track : channelTracks(*edit))
    {
        if (!trackKind::isMidi(track->state) || !followsTransposition(track->state)) continue;
        for (auto* item : track->getClips())
            if (auto* midi = dynamic_cast<te::MidiClip*>(item))
            {
                const auto offsetBeats = midi->getStartBeat().inBeats() - midi->getOffsetInBeats().inBeats();
                const auto end = midi->getEndBeat().inBeats();
                for (auto* note : midi->getSequence().getNotes())
                {
                    const auto beat = offsetBeats + note->getStartBeat().inBeats();
                    if (beat < from || beat >= to || beat < midi->getStartBeat().inBeats() || beat >= end) continue;
                    const auto sounding = note->getNoteNumber() + transpose::offsetAt(events, beat);
                    if (sounding < 0 || sounding > 127) ++count;
                }
            }
    }
    return count;
}

transpose::PitchCurve ProjectSession::pitchCurveOf(const te::WaveAudioClip& wave) const
{
    if (!edit) return {};
    const auto events = transpositions();
    if (!transpose::anyNonZero(events)) return {};
    auto* track = dynamic_cast<te::AudioTrack*>(wave.getTrack());
    if (!track || !followsTransposition(track->state)) return {};
    const auto& tempo = edit->tempoSequence;
    const auto position = wave.getPosition();
    const auto start = position.getStart().inSeconds(), end = position.getEnd().inSeconds();
    const auto offset = position.getOffset().inSeconds();
    const auto pitchAtTime = [&](double seconds)
    { return transpose::offsetAt(events, tempo.toBeats(te::TimePosition::fromSeconds(seconds)).inBeats()); };
    transpose::PitchCurve curve;
    // A looped part repeats its file: it plays at the offset of its start throughout (a documented limit).
    if (wave.isLooping())
    {
        if (const int pitch = pitchAtTime(start); pitch != 0) curve.push_back({ 0.0, pitch });
        return curve;
    }
    // The copy plays at speed 1: copy second t sounds at project second start − offset + t; a reversed part plays the
    // copy backwards, so t sounds at start − offset + (length − t).
    const bool reversed = wave.getIsReversed();
    double length = 0;
    if (reversed)
    {
        const auto file = projectPackage::resolve(mediaRoot(), originalReferenceOf(wave));
        length = (file.existsAsFile() ? te::AudioFile(*engine, file).getLength() : 0.0) * stretchRatioOf(wave);
        if (!(length > 0)) return {};
    }
    const auto timeOf = [&](double copySeconds) { return start - offset + (reversed ? length - copySeconds : copySeconds); };
    const auto copyOf = [&](double projectSeconds) { const auto t = projectSeconds - start + offset; return reversed ? length - t : t; };
    std::vector<double> cuts { 0.0 };
    for (const auto& e : events)
    {
        const auto at = tempo.toTime(te::BeatPosition::fromBeats(e.start)).inSeconds();
        if (at > start && at < end) cuts.push_back(std::max(0.0, copyOf(at)));
    }
    std::sort(cuts.begin(), cuts.end());
    cuts.erase(std::unique(cuts.begin(), cuts.end(), [](double a, double b) { return std::abs(a - b) < 1.0e-9; }), cuts.end());
    for (size_t i = 0; i < cuts.size(); ++i)
    {
        // Each piece takes the offset heard in its middle (its first moment for the last, open-ended piece),
        // clamped into the part so the region before its start follows the part's first offset.
        const auto probe = i + 1 < cuts.size() ? (cuts[i] + cuts[i + 1]) / 2 : cuts[i] + 1.0e-4;
        const auto pitch = pitchAtTime(std::clamp(timeOf(probe), start, std::max(start, end - 1.0e-6)));
        if (curve.empty() ? pitch != 0 || i + 1 < cuts.size() : curve.back().second != pitch) curve.push_back({ cuts[i], pitch });
    }
    if (std::all_of(curve.begin(), curve.end(), [](const auto& point) { return point.second == 0; })) return {};
    if (!curve.empty()) curve.front().first = 0.0;
    return curve;
}

void ProjectSession::refreshTransposition()
{
    auto& registry = transpose::Registry::instance();
    if (!edit) { registry.clear(); return; }
    const auto events = transpositions();
    std::shared_ptr<const transpose::Snapshot> snapshot;
    if (transpose::anyNonZero(events)) snapshot = std::make_shared<const transpose::Snapshot>(transpose::Snapshot { events });
    for (auto* track : channelTracks(*edit))
        registry.publish(track->itemID.getRawID(), followsTransposition(track->state) ? snapshot : nullptr);
    registry.sweep();
    // Audio parts render (or drop) their shifted copies; the copy playing now plays on until the new one is ready.
    resumeWarpRenders();
}

// Every take of every part, not only the one in front.
static void forEachNoteList(te::AudioTrack& track, const std::function<void(te::MidiClip&, te::MidiList&)>& visit)
{
    for (auto* item : track.getClips())
        if (auto* midi = dynamic_cast<te::MidiClip*>(item))
            for (int take = 0; take < std::max(1, midi->getNumTakes(false)); ++take)
                if (auto* list = midi->getNumTakes(false) > 0 ? midi->getTakeSequence(take) : &midi->getSequence()) visit(*midi, *list);
}

void ProjectSession::rememberNotesBeforeTransposedTake(te::AudioTrack& track)
{
    notesBeforeTransposedTake.clear();
    forEachNoteList(track, [this](te::MidiClip&, te::MidiList& list)
    { for (auto* note : list.getNotes()) notesBeforeTransposedTake.push_back(note->state); });
}

void ProjectSession::transposeRecordedTake(te::AudioTrack& track)
{
    const auto before = std::exchange(notesBeforeTransposedTake, {});
    transposeDropped = 0;
    const auto events = transpositions();
    if (!transpose::anyNonZero(events) || !followsTransposition(track.state)) return;
    auto& undo = edit->getUndoManager();
    forEachNoteList(track, [&](te::MidiClip& midi, te::MidiList& list)
    {
        const auto contentStart = midi.getStartBeat().inBeats() - midi.getOffsetInBeats().inBeats();
        const auto notes = list.getNotes(); // a copy: dropped notes leave the list
        for (auto* note : notes)
        {
            if (std::find(before.begin(), before.end(), note->state) != before.end()) continue;
            const auto written = note->getNoteNumber() - transpose::offsetAt(events, contentStart + note->getStartBeat().inBeats());
            if (written < 0 || written > 127) { list.removeNote(*note, &undo); ++transposeDropped; continue; }
            note->setNoteNumber(written, &undo);
        }
    });
}
}
