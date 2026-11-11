#pragma once
#include "ProjectSession.h"
#include <algorithm>
#include <cmath>

namespace composer
{
// Preview values retain Tracktion identities; the model changes only on commit.
// D37: the right edge may leave the part and the model grows the part on commit. Only the project
// origin is a hard wall: partStart is the part's absolute start, so a part away from zero can also
// grow to the left. Other notes keep their absolute musical positions when the boundary moves.
inline std::vector<NoteEdit> movedNotes(std::vector<NoteEdit> notes, double clipLength, double beats,
                                        int semitones, double partStart = 0.0)
{
    if (notes.empty() || !std::isfinite(beats)) return notes;
    double first = std::numeric_limits<double>::max();
    int low = 127, high = 0;
    for (const auto& note : notes)
    {
        first = std::min(first, note.value.start);
        low = std::min(low, note.value.pitch);
        high = std::max(high, note.value.pitch);
    }
    const auto leftLimit = -(partStart + first);
    beats = std::max(beats, leftLimit);
    semitones = std::clamp(semitones, -low, 127 - high);
    for (auto& note : notes)
    {
        note.value.start += beats;
        note.value.pitch += semitones;
    }
    return notes;
}

// D47: call once per part. Each selected note ends at the next later attack of the part (partNotes,
// selected or not) plus the overlap, never past the next start of the same pitch. Notes with no later
// attack keep their length.
inline std::vector<NoteEdit> legatoNotes(std::vector<NoteEdit> selected, const std::vector<NoteEdit>& partNotes,
                                         double overlap)
{
    constexpr double epsilon = 1.0e-9;
    for (auto& note : selected)
    {
        auto next = std::numeric_limits<double>::max();
        for (const auto& other : partNotes)
            if (other.value.start > note.value.start + epsilon) next = std::min(next, other.value.start);
        if (next == std::numeric_limits<double>::max()) continue;
        auto end = next + overlap;
        for (const auto& other : partNotes)
            if (other.value.pitch == note.value.pitch && other.value.start > note.value.start + epsilon)
                end = std::min(end, other.value.start);
        note.value.duration = end - note.value.start;
    }
    return selected;
}

inline std::vector<NoteEdit> resizedNotes(std::vector<NoteEdit> notes, double clipLength, double delta)
{
    if (notes.empty() || !std::isfinite(delta)) return notes;
    double minimumDelta = -clipLength;
    for (const auto& note : notes)
        minimumDelta = std::max(minimumDelta, std::min(1.0 / 960.0, note.value.duration) - note.value.duration);
    delta = std::max(delta, minimumDelta);
    for (auto& note : notes) note.value.duration += delta;
    return notes;
}

// Left-edge resize: the start follows the pointer while every right edge stays fixed. The shared
// delta is clamped by the project origin and the shortest note, so the group keeps its durations' order.
inline std::vector<NoteEdit> resizedNotesFromStart(std::vector<NoteEdit> notes, double clipLength, double delta,
                                                   double partStart = 0.0)
{
    if (notes.empty() || !std::isfinite(delta)) return notes;
    double minimumDelta = -clipLength, maximumDelta = clipLength;
    for (const auto& note : notes)
    {
        const auto end = note.value.start + note.value.duration;
        const auto minimumDuration = std::min(1.0 / 960.0, note.value.duration);
        minimumDelta = std::max(minimumDelta, -(partStart + note.value.start));
        maximumDelta = std::min(maximumDelta, end - minimumDuration - note.value.start);
    }
    delta = std::clamp(delta, minimumDelta, maximumDelta);
    for (auto& note : notes)
    {
        const auto end = note.value.start + note.value.duration;
        const auto minimumDuration = std::min(1.0 / 960.0, note.value.duration);
        note.value.start += delta;
        note.value.duration -= delta;
        // Floating-point clamp can land one ulp below the floor; keep the invariant exact.
        if (note.value.duration < minimumDuration)
        {
            note.value.duration = minimumDuration;
            note.value.start = end - minimumDuration;
        }
    }
    return notes;
}
// A Paint stroke lays notes end to end: the cell under the pointer is stepped from the stroke's first
// note by whole note lengths, so a note longer than the grid never overlaps the previous one.
inline double paintStepStart(double anchorStart, double cell, double duration)
{
    if (duration <= 0 || !std::isfinite(cell)) return anchorStart;
    return anchorStart + std::floor((cell - anchorStart) / duration + 1.0e-9) * duration;
}
}
