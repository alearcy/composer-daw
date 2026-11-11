#pragma once
#include <juce_data_structures/juce_data_structures.h>
#include <juce_graphics/juce_graphics.h>

namespace composer::arrangementTrack
{
// D53: song-form blocks (Intro, Verse, Chorus...) in beats, stored in the edit state so they
// save and undo with the document. Blocks never overlap.
inline const juce::Identifier list { "composerArrangement" }, block { "BLOCK" }, id { "id" }, name { "name" },
                               colour { "colour" }, start { "start" }, end { "end" }, loose { "loose" },
                               shown { "shown" }, playlist { "playlist" };
struct Block
{
    int id = 0;
    juce::String name;
    juce::Colour colour;
    double start = 0, end = 0;
    double length() const { return end - start; }
    bool contains(double beat) const { return beat >= start - 1.0e-6 && beat < end - 1.0e-6; }
    bool overlaps(double a, double b) const { return a < end - 1.0e-6 && b > start + 1.0e-6; }
    bool operator==(const Block&) const = default;
};
}
