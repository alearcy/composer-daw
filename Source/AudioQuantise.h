#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include "StretchMode.h"
#include <atomic>
#include <cstdint>
#include <vector>

// D73: audio quantise as plain values, so the session only reads parts and writes the result and the tests check
// the arithmetic without a window. Times are seconds in the part's file ("source") or in its warped file ("warp");
// both files are equally long: the warp map is anchored at 0 → 0 and length → length.
namespace composer::audioQuantise
{
inline constexpr double minimumGap = 0.001;  // seconds between two markers, on both sides of the map
inline constexpr double defaultThresholdDb = -30.0; // a candidate whose peak is below this is not a transient
inline constexpr double minimumThresholdDb = -60.0;
inline constexpr double sameHit = 0.02; // seconds: guide attacks closer than this are merged

// ---- Onsets -------------------------------------------------------------------------------------

// A candidate attack: its time and its peak (the largest absolute sample of any channel in the 30 ms after it,
// the level the waveform draws). A threshold on the peak picks the transients, so changing it detects nothing.
struct Onset
{
    double seconds = 0;
    float peak = 0;
};
// The candidate attacks of `audio` (all channels summed), in seconds from its first sample, ascending, at least
// 30 ms apart. Each time is refined to the first sample of the rise. Any thread.
std::vector<Onset> detectOnsets(const juce::AudioBuffer<float>& audio, double sampleRate);
// Reads `file` (played backwards when `reversed`, so the attacks are those heard) and detects its onsets, in
// the file's forward seconds. Empty when the file cannot be read or `cancel` is set.
std::vector<Onset> detectOnsets(const juce::File& file, bool reversed, const std::atomic<bool>& cancel);

// ---- Warp map -----------------------------------------------------------------------------------

// `kind` is the session's bookkeeping, never part of the map: an own marker is one of the part's transients (it
// pulls only while that transient is active), an edge pins the part's start or end, a guided one was written at a
// guide's hit for a part that follows the guides.
enum class MarkerKind : std::uint8_t { own, edge, guided };
struct Marker
{
    double source = 0, warp = 0;
    MarkerKind kind = MarkerKind::own;
    bool operator==(const Marker&) const = default;
};
// The markers kept: inside (0, length) on both sides, sorted by source, each side strictly increasing with at
// least minimumGap between neighbours and from the anchors. Later conflicting markers are dropped.
std::vector<Marker> normalised(std::vector<Marker>, double length);
// Piecewise-linear through the anchors and the (normalised) markers.
double warpOf(const std::vector<Marker>&, double length, double source);
double sourceOf(const std::vector<Marker>&, double length, double warp);
// A stable name for a warped file: the source reference and the markers.
juce::String warpKey(const juce::String& sourceReference, const std::vector<Marker>&);

// D75: everything a part's played copy is rendered from. The warp map (source → warp seconds, equal lengths), then
// the part's edge stretch (D71: the copy is `ratio` times as long, output = warp × ratio), with the part's stretch
// mode. Rhythmic also keeps `attacks` (source seconds, the part's transients) at speed 1 with their own samples.
struct Plan
{
    std::vector<Marker> markers;
    double ratio = 1;
    stretch::Mode mode = stretch::Mode::polyphonic;
    std::vector<double> attacks;
    // D78: the global transposition, (seconds in the copy, semitones) from each change on; empty = untransposed.
    // Pitch is shifted by the stretcher; a Tape part follows its map's speed as pitch plus this offset, and no
    // attack keeps its own samples where the offset is not 0.
    std::vector<std::pair<double, int>> pitch;
    bool operator==(const Plan&) const = default;
};
// A stable name for a played copy. A plain warp (ratio 1, Polyphonic) keeps warpKey, so pre-D75 copies stay valid.
juce::String stretchKey(const juce::String& sourceReference, const Plan&);
// The copy's length in samples for a file of `sourceSamples`.
juce::int64 stretchedLength(juce::int64 sourceSamples, double ratio);

// Renders `source` through `plan` into `destination` (32-bit float WAV, same rate and channels). Polyphonic, Light
// and Rhythmic: pitch preserved, through Signalsmith Stretch fed as one continuous stream, so a ratio change never
// clicks; around each marker (and, Rhythmic, each attack) the source's own samples keep the attack exact, and
// every output sample plays the source moment the map puts there (no stretcher latency). Tape: resampled through
// the map (windowed sinc, band-limited when it plays faster), so speed and pitch change together. With a `base`
// (an earlier copy and its plan, the same ratio, mode and attacks) only the range where the map changed is
// rendered, 0.25 s past both ends and blended over 10 ms; the rest is copied. Writes nothing on failure or when
// `cancel` is set. Any thread.
struct Base
{
    juce::File file;
    std::vector<Marker> markers;
    double ratio = 1;
    stretch::Mode mode = stretch::Mode::polyphonic;
    std::vector<double> attacks;
    std::vector<std::pair<double, int>> pitch;
};
bool renderStretch(const juce::File& source, const juce::File& destination, const Plan& plan,
                   const std::atomic<bool>& cancel, std::atomic<float>& progress, const Base& base = {});
// D73's warp alone: renderStretch at ratio 1, Polyphonic.
bool renderWarp(const juce::File& source, const juce::File& destination, const std::vector<Marker>& markers,
                const std::atomic<bool>& cancel, std::atomic<float>& progress, const Base& base = {});
// The warp seconds where two maps differ (low ≥ high when they are the same).
std::pair<double, double> changedRange(const std::vector<Marker>& before, const std::vector<Marker>& after, double length);

// ---- Slice --------------------------------------------------------------------------------------

// One piece of a sliced part, in project seconds before the move: [from, to) of the original part, placed at
// from + shift with `length` (longer than to − from: the piece is stretched to close a gap; shorter: trimmed
// at its end where the next piece begins). `lead` is how far its start reaches back (the crossfade).
struct Piece
{
    double from = 0, to = 0, shift = 0, length = 0, lead = 0;
};
// The part [start, end) cut `crossfade` before each attack in `attacks` (project seconds, ascending) that leaves
// at least 2 × crossfade on both sides; each piece after a cut moves so its attack lands on its target. A gap is
// closed by stretching the earlier piece, at most to `maximumStretch` (what is left of a larger gap stays
// silent: extending its end would play the next attack twice); an overlap trims it. Every piece but the first reaches back `crossfade` over the previous one.
std::vector<Piece> slicePlan(double start, double end, const std::vector<double>& attacks, const std::vector<double>& targets,
                             double crossfade, double maximumStretch);
}
