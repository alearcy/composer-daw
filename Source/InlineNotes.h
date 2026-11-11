#pragma once
#include "ProjectSession.h"
#include <algorithm>
#include <cmath>

namespace composer::inlineNotes
{
// D49: geometry of a part edited in place in the arrangement. Values are part-local beats; Tracktion
// stays the note authority.
struct Axis
{
    int low = 54, high = 65; // inclusive pitches, at least one octave
    bool operator==(const Axis&) const = default;
};

// The axis moved by a scroll offset in semitones, kept inside the MIDI range.
inline Axis scrolled(Axis axis, int offset)
{
    offset = std::clamp(offset, -axis.low, 127 - axis.high);
    return { axis.low + offset, axis.high + offset };
}

inline Axis fit(const std::vector<NoteEdit>& notes)
{
    if (notes.empty()) return {};
    int low = 127, high = 0;
    for (const auto& note : notes)
    {
        low = std::min(low, note.value.pitch);
        high = std::max(high, note.value.pitch);
    }
    low -= 1; high += 1;
    if (const int missing = 12 - (high - low + 1); missing > 0) { low -= missing / 2; high += missing - missing / 2; }
    if (low < 0) { high -= low; low = 0; }
    if (high > 127) { low -= high - 127; high = 127; }
    return { std::max(0, low), std::min(127, high) };
}

// A pitch past the frozen axis grows it by at most one semitone; returns the pitch it may take.
inline int reach(Axis& axis, int pitch)
{
    pitch = std::clamp(pitch, std::max(0, axis.low - 1), std::min(127, axis.high + 1));
    axis.low = std::min(axis.low, pitch);
    axis.high = std::max(axis.high, pitch);
    return pitch;
}

struct Layout
{
    juce::Rectangle<float> notes, velocity; // velocity is empty when the lane is hidden
    double length = 16;
    Axis axis;
    float row() const { return notes.getHeight() / static_cast<float>(axis.high - axis.low + 1); }
    int rowPixels() const { return juce::roundToInt(row()); }
    float xOf(double beat) const { return notes.getX() + static_cast<float>(beat / length) * notes.getWidth(); }
    double beatAt(float x) const { return (x - notes.getX()) / std::max(1.0f, notes.getWidth()) * length; }
    int pitchAt(float y) const { return axis.high - static_cast<int>(std::floor((y - notes.getY()) / row())); }
    juce::Rectangle<float> note(const NoteValue& n) const
    {
        const float x = xOf(n.start), height = std::max(1.0f, row() - (row() >= 4 ? 1.0f : 0.0f));
        return { x, notes.getY() + (axis.high - n.pitch) * row(), std::max(1.0f, xOf(n.start + n.duration) - x), height };
    }
    float velocityY(int value) const
    { return velocity.getBottom() - (velocity.getHeight() - 2) * static_cast<float>(value) / 127.0f; }
    int velocityAt(float y) const
    { return std::clamp(juce::roundToInt((velocity.getBottom() - y) * 127 / std::max(1.0f, velocity.getHeight() - 2)), 1, 127); }
};

// The part body below its label strip; the velocity lane, when shown, takes the bottom of it.
// The axis is the track's (D49 amendment), so every inline part of a track shares its rows.
// velocityHeight 0 hides the lane; otherwise it keeps at least 12 px of note rows above it.
inline Layout layout(juce::Rectangle<float> body, double length, Axis axis, int velocityHeight)
{
    Layout result;
    result.length = std::max(1.0e-6, length);
    result.axis = axis;
    if (velocityHeight > 0 && body.getHeight() >= 20)
        result.velocity = body.removeFromBottom(std::clamp(static_cast<float>(velocityHeight), 8.0f, body.getHeight() - 12.0f));
    // Whole-pixel rows, as in the piano roll, so the header keybed lines up with every note row.
    const auto rows = axis.high - axis.low + 1;
    const auto row = std::max(1.0f, std::floor(body.getHeight() / static_cast<float>(rows)));
    result.notes = body.withHeight(row * static_cast<float>(rows));
    return result;
}
}
