#include "ProjectSession.h"
#include "ChordInput.h"

// D06.1: the chord lane's model (chords and scale changes on the edit state, under the edit's undo
// manager), the chord heard on the MIDI inputs and armed chord recording. Message thread only,
// except ChordInput::handleIncomingMidiMessage, which runs on the MIDI thread.
namespace composer
{
namespace te = tracktion;

namespace
{
const juce::Identifier chordListId ("COMPOSERCHORDS"), chordItem ("CHORD"), scaleItem ("SCALE"),
    idProperty ("id"), startProperty ("start"), endProperty ("end"), rootProperty ("root"), qualityProperty ("quality"),
    extensionProperty ("extension"), majorSeventhProperty ("majorSeventh"), alterationsProperty ("alterations"),
    bassProperty ("bass"), keyProperty ("key"), modeProperty ("mode");

// Values come from a file: every field is clamped to what the model can hold.
chord::Chord readChord(const juce::ValueTree& item)
{
    chord::Chord c;
    c.root = chord::wrap(static_cast<int>(item[rootProperty]));
    c.quality = static_cast<chord::Quality>(std::clamp(static_cast<int>(item[qualityProperty]), 0, static_cast<int>(chord::Quality::power)));
    c.extension = static_cast<chord::Extension>(std::clamp(static_cast<int>(item[extensionProperty]), 0, static_cast<int>(chord::Extension::sixNine)));
    c.majorSeventh = static_cast<bool>(item[majorSeventhProperty]);
    c.alterations = static_cast<int>(item[alterationsProperty]) & ((1 << chord::alterationCount) - 1);
    const int bass = item.hasProperty(bassProperty) ? static_cast<int>(item[bassProperty]) : -1;
    c.bass = bass < 0 ? -1 : chord::wrap(bass);
    if (c.bass == c.root) c.bass = -1;
    return c;
}

juce::ValueTree chordTree(const chord::Event& e)
{
    return juce::ValueTree(chordItem, { { idProperty, e.id }, { startProperty, e.start }, { endProperty, e.end },
        { rootProperty, e.chord.root }, { qualityProperty, static_cast<int>(e.chord.quality) },
        { extensionProperty, static_cast<int>(e.chord.extension) }, { majorSeventhProperty, e.chord.majorSeventh },
        { alterationsProperty, e.chord.alterations }, { bassProperty, e.chord.bass } });
}

bool finite(double value) { return std::isfinite(value); }
}

void ProjectSession::syncChordInput()
{
    if (!chordInput) chordInput = std::make_unique<ChordInput>();
    std::vector<te::PhysicalMidiInputDevice*> available;
    for (const auto& device : engine->getDeviceManager().getMidiInDevices())
        if (auto* physical = dynamic_cast<te::PhysicalMidiInputDevice*>(device.get())) available.push_back(physical);
    // A vanished device must never be touched again: it is only forgotten.
    std::erase_if(chordInputDevices, [&](auto* device)
    { return std::find(available.begin(), available.end(), device) == available.end(); });
    for (auto* device : available)
        if (std::find(chordInputDevices.begin(), chordInputDevices.end(), device) == chordInputDevices.end())
        {
            device->addListener(chordInput.get());
            chordInputDevices.push_back(device);
        }
}

void ProjectSession::detachChordInput()
{
    if (!chordInput) return;
    for (const auto& device : engine->getDeviceManager().getMidiInDevices())
        if (auto* physical = dynamic_cast<te::PhysicalMidiInputDevice*>(device.get()))
            if (std::find(chordInputDevices.begin(), chordInputDevices.end(), physical) != chordInputDevices.end())
                physical->removeListener(chordInput.get());
    chordInputDevices.clear();
}

std::vector<int> ProjectSession::chordInputPitches() const
{
    std::vector<int> result;
    if (!chordInput) return result;
    for (int pitch = 0; pitch < 128; ++pitch)
        if (chordInput->held[(size_t) pitch].load(std::memory_order_relaxed) > 0
            || chordInput->sustained[(size_t) pitch].load(std::memory_order_relaxed))
            result.push_back(pitch);
    return result;
}

juce::ValueTree ProjectSession::chordList(bool create)
{
    if (!edit) return {};
    return create ? edit->state.getOrCreateChildWithName(chordListId, &edit->getUndoManager())
                  : edit->state.getChildWithName(chordListId);
}

std::vector<chord::Event> ProjectSession::chords() const
{
    std::vector<chord::Event> result;
    if (!edit) return result;
    for (const auto& item : edit->state.getChildWithName(chordListId))
    {
        if (!item.hasType(chordItem)) continue;
        chord::Event e { static_cast<int>(item[idProperty]), item[startProperty], item[endProperty], readChord(item) };
        if (e.id <= 0 || !finite(e.start) || !finite(e.end) || e.start < 0 || e.end <= e.start + chord::epsilon) continue;
        result.push_back(e);
    }
    return chord::sorted(result);
}

std::optional<chord::Event> ProjectSession::chordById(int id) const
{
    for (const auto& e : chords())
        if (e.id == id) return e;
    return {};
}

std::vector<chord::ScaleEvent> ProjectSession::scaleChanges() const
{
    std::vector<chord::ScaleEvent> result;
    if (!edit) return result;
    for (const auto& item : edit->state.getChildWithName(chordListId))
    {
        if (!item.hasType(scaleItem)) continue;
        chord::ScaleEvent s { static_cast<int>(item[idProperty]), item[startProperty],
            { chord::wrap(static_cast<int>(item[keyProperty])),
              static_cast<chord::Mode>(std::clamp(static_cast<int>(item[modeProperty]), 0, chord::modeCount - 1)) } };
        if (s.id <= 0 || !finite(s.start) || s.start < 0) continue;
        result.push_back(s);
    }
    return chord::sorted(result);
}

chord::Scale ProjectSession::scaleAt(double beat) const { return chord::scaleAt(scaleChanges(), beat); }

namespace
{
std::vector<int> chordIds(const std::vector<chord::Event>& events)
{
    std::vector<int> ids;
    for (const auto& e : events) ids.push_back(e.id);
    return ids;
}
}

// Writes the whole lane in place of the stored chords, keeping the scale changes.
static void writeChords(juce::ValueTree list, const std::vector<chord::Event>& events, juce::UndoManager& undo)
{
    for (int i = list.getNumChildren(); --i >= 0;)
        if (list.getChild(i).hasType(chordItem)) list.removeChild(i, &undo);
    for (const auto& e : events) list.appendChild(chordTree(e), &undo);
}

juce::Result ProjectSession::addChord(double start, double end, const chord::Chord& value, int* createdId)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    if (!finite(start) || !finite(end) || start < 0 || end <= start + chord::epsilon)
        return juce::Result::fail("A chord needs a length.");
    const auto existing = chords();
    chord::Event e { chord::firstFreeId(chordIds(existing)), start, end, value };
    edit->getUndoManager().beginNewTransaction("Add chord");
    writeChords(chordList(true), chord::place(existing, { e }), edit->getUndoManager());
    if (createdId) *createdId = e.id;
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::updateChords(const std::vector<chord::Event>& changed, const juce::String& undoName)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    if (changed.empty()) return juce::Result::ok();
    for (const auto& e : changed)
        if (e.id <= 0 || !finite(e.start) || !finite(e.end) || e.start < 0 || e.end <= e.start + chord::epsilon)
            return juce::Result::fail("A chord needs a length.");
    edit->getUndoManager().beginNewTransaction(undoName);
    writeChords(chordList(true), chord::place(chords(), changed), edit->getUndoManager());
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::removeChords(const std::vector<int>& ids)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    auto remaining = chords();
    const auto before = remaining.size();
    std::erase_if(remaining, [&ids](const chord::Event& e) { return std::find(ids.begin(), ids.end(), e.id) != ids.end(); });
    if (remaining.size() == before) return juce::Result::fail("Select a chord first.");
    edit->getUndoManager().beginNewTransaction(ids.size() == 1 ? "Delete chord" : "Delete chords");
    writeChords(chordList(true), remaining, edit->getUndoManager());
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::addScaleChange(double start, const chord::Scale& scale, int* createdId)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    if (!finite(start) || start < 0) return juce::Result::fail("A scale change needs a position.");
    const auto existing = scaleChanges();
    for (auto s : existing)
        if (std::abs(s.start - start) < chord::epsilon)
        {
            s.scale = scale;
            if (createdId) *createdId = s.id;
            return updateScaleChange(s);
        }
    std::vector<int> used;
    for (const auto& s : existing) used.push_back(s.id);
    const int id = chord::firstFreeId(used);
    auto& undo = edit->getUndoManager();
    undo.beginNewTransaction("Add scale change");
    chordList(true).appendChild(juce::ValueTree(scaleItem, { { idProperty, id }, { startProperty, start },
        { keyProperty, scale.key }, { modeProperty, static_cast<int>(scale.mode) } }), &undo);
    if (createdId) *createdId = id;
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::updateScaleChange(const chord::ScaleEvent& changed)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    if (!finite(changed.start) || changed.start < 0) return juce::Result::fail("A scale change needs a position.");
    auto list = chordList(false);
    for (auto item : list)
        if (item.hasType(scaleItem) && static_cast<int>(item[idProperty]) != changed.id
            && std::abs(static_cast<double>(item[startProperty]) - changed.start) < chord::epsilon)
            return juce::Result::fail("Another scale change already starts there.");
    for (auto item : list)
        if (item.hasType(scaleItem) && static_cast<int>(item[idProperty]) == changed.id)
        {
            auto& undo = edit->getUndoManager();
            undo.beginNewTransaction("Change scale");
            item.setProperty(startProperty, changed.start, &undo);
            item.setProperty(keyProperty, chord::wrap(changed.scale.key), &undo);
            item.setProperty(modeProperty, static_cast<int>(changed.scale.mode), &undo);
            modified = true;
            return juce::Result::ok();
        }
    return juce::Result::fail("That scale change no longer exists.");
}

juce::Result ProjectSession::removeScaleChanges(const std::vector<int>& ids)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    auto list = chordList(false);
    auto& undo = edit->getUndoManager();
    bool any = false;
    for (int i = list.getNumChildren(); --i >= 0;)
        if (const auto item = list.getChild(i); item.hasType(scaleItem)
            && std::find(ids.begin(), ids.end(), static_cast<int>(item[idProperty])) != ids.end())
        {
            if (!any) undo.beginNewTransaction("Delete scale change");
            any = true;
            list.removeChild(i, &undo);
        }
    if (!any) return juce::Result::fail("Select a scale change first.");
    modified = true;
    return juce::Result::ok();
}

void ProjectSession::setChordLaneArmed(bool armed)
{
    // Disarming mid-take keeps what was heard: Stop still commits it.
    chordLaneView.armed = armed;
    if (armed) chordLaneView.shown = true;
    if (!armed && chordTakeOnly) stop();
}

void ProjectSession::beginChordTake()
{
    chordTake.emplace();
    chordTakeEvents.clear();
    // A looped take starts at the loop start, as Tracktion picks it; the count-in before it is not heard.
    chordTakeStart = loopEnabled ? loopRangeInBeats().startBeats : positionInBeats();
    chordTakeLastBeat = chordTakeStart;
}

void ProjectSession::updateChordRecording()
{
    if (!chordTake || !edit) return;
    // A chord-only take whose transport stopped by itself (device loss) still commits what it heard.
    if (chordTakeOnly && !edit->getTransport().isPlaying()) { stop(); return; }
    if (!isRecording()) return;
    const double beat = positionInBeats();
    // Nothing before the take's start is heard: the count-in (a looped take starts at the loop start,
    // so a pass that wraps never goes below it).
    if (beat < chordTakeStart - 1.0e-3) return;
    const auto snap = [this](double b) { return std::max(0.0, snapToGrid(b, viewZoom().arrangementPixelsPerBeat)); };
    // A loop pass starts again: the pass heard so far ends at the loop end.
    if (beat < chordTakeLastBeat - 1.0e-3)
    {
        const auto heard = chordTake->finish(snap(loopEnabled ? loopRangeInBeats().endBeats : chordTakeLastBeat));
        chordTakeEvents.insert(chordTakeEvents.end(), heard.begin(), heard.end());
        chordTake.emplace();
    }
    chordTakeLastBeat = beat;
    chordTake->hear(snap(beat), playedChord());
}

void ProjectSession::commitChordTake(bool insideTakeTransaction)
{
    if (!chordTake || !edit) { chordTake.reset(); return; }
    const double end = std::max(0.0, snapToGrid(chordTakeLastBeat, viewZoom().arrangementPixelsPerBeat));
    auto heard = std::exchange(chordTakeEvents, {});
    const auto last = chordTake->finish(end);
    heard.insert(heard.end(), last.begin(), last.end());
    chordTake.reset();
    if (heard.empty()) return;
    // Later passes win where loop passes overlap: they are placed last.
    auto lane = chords();
    for (auto e : heard)
    {
        if (e.end <= e.start + chord::epsilon) continue;
        e.id = chord::firstFreeId(chordIds(lane));
        lane = chord::place(lane, { e });
    }
    if (!insideTakeTransaction) edit->getUndoManager().beginNewTransaction("Record chords");
    writeChords(chordList(true), lane, edit->getUndoManager());
    modified = true;
}
}
