#pragma once
// D117: the MusicXML 4.0 writer. Plain data in (all times in quarter notes from the first exported bar), a
// score-partwise document out; rhythm, voices, clefs and spelling are the D86 transcription's.
#include "ScoreDynamics.h"
#include "ScoreTranscription.h"
#include <juce_core/juce_core.h>
#include <map>
#include <set>

namespace composer::musicxml
{
struct Part
{
    juce::String name;
    score::Input input; // Pitches, keys and chord symbols already written (transposed).
    score::Settings settings;
    int transposition = 0; // Written = sounding + transposition, in semitones.
    std::vector<dynamics::Mark> dynamics;
    // The articulation in force from a beat on, sorted; an empty name ends it.
    std::vector<std::pair<double, juce::String>> articulations;
    bool slurs = false; // Slurs from legato playing; never on a grand staff.
    bool operator==(const Part&) const = default;
};

struct Tempo
{
    double beat = 0, bpm = 120;
    bool ramp = false; // The tempo glides to the next entry.
    bool operator==(const Tempo&) const = default;
};

struct Harmony
{
    double beat = 0;
    int rootStep = 0, rootAlter = 0, bassStep = -1, bassAlter = 0;
    juce::String kind, text; // The MusicXML kind and the symbol's suffix as Clef shows it.
    bool operator==(const Harmony&) const = default;
};

struct Document
{
    juce::String title;
    std::vector<Part> parts;
    std::vector<Tempo> tempos;
    std::vector<Harmony> harmony; // Written once, above the first part.

    // D120: what the printed page adds. Bars are named by their number, `firstBar` for the first one.
    int firstBar = 1;
    std::vector<std::pair<int, int>> brackets; // First and last part of each bracketed family.
    std::vector<std::pair<double, juce::String>> rehearsals;
    std::map<int, juce::String> barTexts;  // Above the first part.
    std::set<int> systemBreaks, pageBreaks; // The bars that start a system or a page.
    bool multiRests = false;                // A single part's runs of empty bars become one rest each.
    bool hideEmptyStaves = false;           // A system leaves out the staves with no notes in it.
    bool hideOnFirstSystem = false;         // The first system too; otherwise it shows every staff.
    int headerLines = 0;                    // Blank lines the engraver leaves above the first system.
    int fromBar = 0, toBar = 0;             // Only these bars are written, to flow one stretch on its own; 0: all.
    bool operator==(const Document&) const = default;
};

// True when no two notes overlap for more than half of the shorter one: slurs default on for such a track.
bool isSingleLine(const std::vector<score::SourceNote>&);

juce::String write(const Document&);
}
