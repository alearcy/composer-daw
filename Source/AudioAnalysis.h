#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_data_structures/juce_data_structures.h>
#include <atomic>
#include <optional>
#include <vector>

// D72: the measurements behind Normalise and Strip silence. A part's visible region is read from its file off the
// message thread (Job); the gains and the kept pieces are pure functions of those measurements, so the call-outs
// preview them live and the tests check them without a window. Files in Audio/ never change while a document is
// open (an import writes under a hidden name and renames), so the job reads them without a lock.
namespace composer::audioAnalysis
{
// What an audio part plays, in its original file: the file seconds [fileFrom, fileTo), slowed by `stretch` (part
// seconds per file second, D71), played backwards when `reversed`.
struct Region
{
    juce::File file;
    double fileFrom = 0, fileTo = 0, stretch = 1;
    bool reversed = false;
    double partSeconds() const { return (fileTo - fileFrom) * stretch; }
};

struct Measurement
{
    bool valid = false;           // the region was read
    float peak = 0;               // linear sample peak across channels
    float lufs = -100;            // EBU R128 integrated loudness (Tracktion's LoudnessMeter)
    bool loudnessValid = false;   // false when no block passed the gates (silence)
    double seconds = 0;           // file seconds measured
    // The sample peak across channels per window, in the order the part plays them (reversed for a reversed
    // part); a window is windowSeconds of the file, windowSeconds × stretch of the part.
    double windowSeconds = 0;
    std::vector<float> windows;
};

// Reads the region in blocks; stops early (an invalid result) when `cancel` is set. Any thread.
Measurement measure(const Region&, const std::atomic<bool>& cancel, std::atomic<float>& progress);

// Measures every region on its own thread. The owner polls done() on the message thread and then reads results();
// destroying the job cancels it and waits for the thread.
class Job final : private juce::Thread
{
public:
    explicit Job(std::vector<Region>);
    ~Job() override;
    bool done() const { return finished.load(std::memory_order_acquire); }
    float progress() const;
    const std::vector<Measurement>& results() const { jassert(done()); return measurements; }
    const std::vector<Region>& regions() const { return inputs; }

private:
    void run() override;
    std::vector<Region> inputs;
    std::vector<Measurement> measurements;
    std::atomic<bool> cancel { false }, finished { false };
    std::atomic<float> current { 0 };
    std::atomic<int> index { 0 };
};

// Normalise.
enum class Mode { peak, loudness };
enum class Scope { each, together };
struct NormaliseSettings
{
    Mode mode = Mode::peak;
    double peakTarget = -1.0;      // dBFS, −30 … 0
    double loudnessTarget = -23.0; // LUFS, −40 … −5
    Scope scope = Scope::each;
};
inline constexpr double minimumGain = -100.0, maximumGain = 24.0; // Tracktion's clip gain range
struct Gain
{
    double db = 0;
    bool clamped = false; // the gain the target asks for is outside −100 … +24 dB
    bool silent = false;  // nothing to measure: the part keeps its gain
    double peakAfter = -100; // dBFS of the sample peak once the gain is set
};
// One gain per measurement. Each part: each to its own target; Together: one gain brings the loudest (the highest
// peak, or the duration-weighted power mean of the parts' integrated loudness) to the target.
std::vector<Gain> normaliseGains(const std::vector<Measurement>&, const NormaliseSettings&);

// Strip silence.
struct StripSettings
{
    double thresholdDb = -50;   // −90 … −10 dB
    double minimumSilence = 0.2; // 10 ms … 5 s
    double preRoll = 0.01;      // 0 … 1 s
    double postRoll = 0.05;     // 0 … 2 s
    double fadeIn = 0.005, fadeOut = 0.005; // 0 … 500 ms
};
// The part-local seconds to keep, in order and disjoint. Empty: nothing reaches the threshold (the part goes);
// one range covering the whole part: there is no silence to strip.
std::vector<juce::Range<double>> keptRanges(const Measurement&, double stretch, double partSeconds, const StripSettings&);
bool keepsWhole(const std::vector<juce::Range<double>>&, double partSeconds);

// The call-outs' last values: application settings, never in a document.
NormaliseSettings loadNormalise(juce::PropertiesFile&);
void save(juce::PropertiesFile&, const NormaliseSettings&);
StripSettings loadStrip(juce::PropertiesFile&);
void save(juce::PropertiesFile&, const StripSettings&);

inline double gainToDb(double linear) { return linear > 0 ? 20.0 * std::log10(linear) : -100.0; }
inline double dbToGain(double db) { return std::pow(10.0, db / 20.0); }
}
