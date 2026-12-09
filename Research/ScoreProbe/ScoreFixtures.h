#pragma once

// E06: probe inputs. The composer's MIDI files, one fixture per track with notes, as D86 writes one staff per track
// (meter and key from the file's meta events, or from a sidecar
// <name>.json: {"meters": [[bar, numerator, denominator], …], "key": {"fifths": -1, "minor": false}}) and a generated
// piano sketch for automated checks.

#include "ScoreTranscription.h"

#include <juce_audio_basics/juce_audio_basics.h>

namespace score
{
struct Fixture
{
    juce::String name;
    Input input;
};

std::vector<Fixture> loadFixtures(const juce::File& midiFile);
juce::Array<juce::File> fixtureFiles(const juce::File& directory);

// A piano sketch in 4/4 (with a 3/4 bar), right-hand melody with dotted rhythms, 16ths and a triplet over a left hand
// of broken chords and held chords. `jitter` 0 gives exactly quantised notes; about 0.06 plays it like a person.
Input generatedSketch(unsigned seed, int bars, double jitter);
}
