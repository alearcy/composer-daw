#include "MidiClip.h"
#include <limits>
#include <set>
#include <stdexcept>

namespace composer
{
MidiClip::MidiClip(Tick length) : lengthTicks(length)
{
    if (length <= 0)
        throw std::invalid_argument("Clip length must be positive");
}

juce::ValueTree MidiClip::find(const juce::String& id) const
{
    return state.getChildWithProperty("id", id);
}

juce::Result MidiClip::validate(const Note& note) const
{
    if (note.id.isEmpty())
        return juce::Result::fail("Note identity is empty");
    if (note.pitch < 0 || note.pitch > 127 || note.velocity < 1 || note.velocity > 127
        || note.channel < 1 || note.channel > 16)
        return juce::Result::fail("Invalid MIDI pitch, velocity or channel");
    // Subtract only after checking bounds, so malformed durations cannot overflow.
    if (note.start < 0 || note.start >= lengthTicks || note.duration <= 0
        || note.duration > lengthTicks - note.start)
        return juce::Result::fail("Note must fit inside the clip");
    return juce::Result::ok();
}

void MidiClip::write(juce::ValueTree tree, const Note& note, juce::UndoManager* undo)
{
    tree.setProperty("id", note.id, undo);
    tree.setProperty("start", note.start, undo);
    tree.setProperty("duration", note.duration, undo);
    tree.setProperty("pitch", note.pitch, undo);
    tree.setProperty("velocity", note.velocity, undo);
    tree.setProperty("channel", note.channel, undo);
}

std::vector<Note> MidiClip::notes() const
{
    std::vector<Note> result;
    result.reserve(static_cast<size_t>(state.getNumChildren()));
    for (const auto& tree : state)
        result.push_back({ tree["id"].toString(), static_cast<Tick>(tree["start"]),
                           static_cast<Tick>(tree["duration"]), static_cast<int>(tree["pitch"]),
                           static_cast<int>(tree["velocity"]), static_cast<int>(tree["channel"]) });
    return result;
}

juce::Result MidiClip::addNotes(const std::vector<Note>& notesToAdd)
{
    std::set<juce::String> seen;
    for (const auto& note : notesToAdd)
    {
        if (auto result = validate(note); result.failed())
            return result;
        if (find(note.id).isValid() || !seen.insert(note.id).second)
            return juce::Result::fail("Duplicate note identity");
    }
    if (notesToAdd.empty())
        return juce::Result::ok();

    history.beginNewTransaction("Add notes");
    for (const auto& note : notesToAdd)
    {
        juce::ValueTree tree { "Note" };
        write(tree, note, nullptr);
        state.appendChild(tree, &history);
    }
    return juce::Result::ok();
}

juce::Result MidiClip::replaceNotes(const std::vector<Note>& replacements)
{
    std::set<juce::String> seen;
    for (const auto& note : replacements)
    {
        if (auto result = validate(note); result.failed())
            return result;
        if (!find(note.id).isValid() || !seen.insert(note.id).second)
            return juce::Result::fail("Unknown or repeated note identity");
    }
    if (replacements.empty())
        return juce::Result::ok();

    history.beginNewTransaction("Edit notes");
    for (const auto& note : replacements)
        write(find(note.id), note, &history);
    return juce::Result::ok();
}

juce::Result MidiClip::removeNotes(const std::vector<juce::String>& ids)
{
    std::set<juce::String> seen;
    for (const auto& id : ids)
        if (!find(id).isValid() || !seen.insert(id).second)
            return juce::Result::fail("Unknown or repeated note identity");
    if (ids.empty())
        return juce::Result::ok();

    history.beginNewTransaction("Delete notes");
    for (const auto& id : ids)
        state.removeChild(find(id), &history);
    return juce::Result::ok();
}

bool MidiClip::undo()
{
    history.beginNewTransaction();
    return history.undo();
}

bool MidiClip::redo()
{
    return history.redo();
}

Tick MidiClip::snap(Tick position, Tick grid)
{
    if (grid <= 0)
        throw std::invalid_argument("Snap grid must be positive");
    position = std::max<Tick>(0, position);
    const auto remainder = position % grid;
    const auto lower = position - remainder;
    if (remainder < grid - remainder)
        return lower;
    // At the integer limit, choose the last representable grid point.
    if (lower > std::numeric_limits<Tick>::max() - grid)
        return lower;
    return lower + grid;
}
}
