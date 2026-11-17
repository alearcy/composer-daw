#include "AudioAnalysis.h"
#include <tracktion_engine/tracktion_engine.h>

namespace composer::audioAnalysis
{
namespace
{
constexpr double windowLength = 0.001; // one peak per millisecond of the file
constexpr float silentPeak = 1.0e-9f;
}

Measurement measure(const Region& region, const std::atomic<bool>& cancel, std::atomic<float>& progress)
{
    Measurement result;
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(region.file));
    if (!reader || reader->sampleRate <= 0 || reader->numChannels == 0) return result;
    const auto rate = reader->sampleRate;
    const auto channels = static_cast<int>(std::min<unsigned int>(reader->numChannels, 2));
    const auto length = reader->lengthInSamples;
    const auto from = juce::jlimit<juce::int64>(0, length, static_cast<juce::int64>(std::floor(region.fileFrom * rate + 1.0e-6)));
    const auto to = juce::jlimit<juce::int64>(from, length, static_cast<juce::int64>(std::ceil(region.fileTo * rate - 1.0e-6)));
    const int window = std::max(1, juce::roundToInt(rate * windowLength));
    result.windowSeconds = window / rate;
    result.seconds = static_cast<double>(to - from) / rate;
    if (to <= from) { result.valid = true; return result; }

    tracktion::LoudnessMeter meter;
    const int block = window * 256;
    meter.prepare(rate, channels, block);
    juce::AudioBuffer<float> buffer(channels, block);
    result.windows.reserve(static_cast<size_t>((to - from) / window + 1));
    for (auto position = from; position < to; position += block)
    {
        if (cancel.load(std::memory_order_relaxed)) return {};
        const auto count = static_cast<int>(std::min<juce::int64>(block, to - position));
        if (!reader->read(&buffer, 0, count, position, true, channels > 1)) return {};
        meter.process(buffer.getArrayOfReadPointers(), channels, count);
        for (int start = 0; start < count; start += window)
        {
            const auto n = std::min(window, count - start);
            float peak = 0;
            for (int c = 0; c < channels; ++c) peak = std::max(peak, buffer.getMagnitude(c, start, n));
            result.windows.push_back(peak);
            result.peak = std::max(result.peak, peak);
        }
        progress.store(static_cast<float>(position + count - from) / static_cast<float>(to - from), std::memory_order_relaxed);
    }
    meter.flush();
    const auto readings = meter.getReadings();
    result.loudnessValid = readings.integratedValid;
    result.lufs = readings.integratedLufs;
    if (region.reversed) std::reverse(result.windows.begin(), result.windows.end());
    result.valid = true;
    return result;
}

Job::Job(std::vector<Region> regions) : juce::Thread("Composer audio analysis"), inputs(std::move(regions))
{
    measurements.reserve(inputs.size());
    startThread(juce::Thread::Priority::low);
}
Job::~Job()
{
    cancel = true;
    stopThread(-1);
}
float Job::progress() const
{
    if (inputs.empty()) return 1.0f;
    return (static_cast<float>(index.load()) + current.load()) / static_cast<float>(inputs.size());
}
void Job::run()
{
    for (size_t i = 0; i < inputs.size() && !cancel.load(); ++i)
    {
        index = static_cast<int>(i);
        current = 0;
        measurements.push_back(measure(inputs[i], cancel, current));
    }
    index = static_cast<int>(inputs.size());
    current = 0;
    finished.store(!cancel.load(), std::memory_order_release);
}

std::vector<Gain> normaliseGains(const std::vector<Measurement>& measurements, const NormaliseSettings& settings)
{
    const bool peakMode = settings.mode == Mode::peak;
    const auto target = peakMode ? settings.peakTarget : settings.loudnessTarget;
    const auto level = [peakMode](const Measurement& m) -> std::optional<double>
    {
        if (!m.valid) return std::nullopt;
        if (peakMode) return m.peak > silentPeak ? std::optional<double>(gainToDb(m.peak)) : std::nullopt;
        return m.loudnessValid ? std::optional<double>(m.lufs) : std::nullopt;
    };
    std::optional<double> together;
    if (settings.scope == Scope::together)
    {
        double power = 0, seconds = 0, loudest = -1.0e9;
        bool any = false;
        for (const auto& m : measurements)
            if (const auto v = level(m))
            {
                any = true;
                loudest = std::max(loudest, *v);
                power += m.seconds * std::pow(10.0, *v / 10.0);
                seconds += m.seconds;
            }
        if (any) together = peakMode ? loudest : seconds > 0 ? 10.0 * std::log10(power / seconds) : loudest;
    }
    std::vector<Gain> gains;
    for (const auto& m : measurements)
    {
        Gain gain;
        const auto own = level(m);
        if (!own) { gain.silent = true; gains.push_back(gain); continue; }
        const auto wanted = target - (together ? *together : *own);
        gain.db = juce::jlimit(minimumGain, maximumGain, wanted);
        gain.clamped = std::abs(gain.db - wanted) > 1.0e-9;
        gain.peakAfter = gainToDb(m.peak) + gain.db;
        gains.push_back(gain);
    }
    return gains;
}

std::vector<juce::Range<double>> keptRanges(const Measurement& m, double stretch, double partSeconds, const StripSettings& s)
{
    std::vector<juce::Range<double>> kept;
    if (!m.valid || m.windows.empty() || partSeconds <= 0) return kept;
    const auto threshold = static_cast<float>(dbToGain(s.thresholdDb));
    const auto step = m.windowSeconds * stretch; // part seconds per window
    // Runs of windows that reach the threshold, in part seconds.
    std::vector<juce::Range<double>> sound;
    for (size_t i = 0; i < m.windows.size(); ++i)
    {
        if (m.windows[i] < threshold) continue;
        const juce::Range<double> here(static_cast<double>(i) * step, std::min(partSeconds, static_cast<double>(i + 1) * step));
        if (!sound.empty() && here.getStart() - sound.back().getEnd() < 1.0e-9) sound.back().setEnd(here.getEnd());
        else sound.push_back(here);
    }
    if (sound.empty()) return kept;
    // A quiet stretch shorter than the minimum silence is kept, at the edges of the part too.
    std::vector<juce::Range<double>> merged { sound.front() };
    for (size_t i = 1; i < sound.size(); ++i)
    {
        if (sound[i].getStart() - merged.back().getEnd() < s.minimumSilence) merged.back().setEnd(sound[i].getEnd());
        else merged.push_back(sound[i]);
    }
    if (merged.front().getStart() < s.minimumSilence) merged.front().setStart(0);
    if (partSeconds - merged.back().getEnd() < s.minimumSilence) merged.back().setEnd(partSeconds);
    // Pre- and post-roll, never outside the part; pieces that meet join.
    for (const auto& run : merged)
    {
        const juce::Range<double> piece(std::max(0.0, run.getStart() - s.preRoll), std::min(partSeconds, run.getEnd() + s.postRoll));
        if (!kept.empty() && piece.getStart() <= kept.back().getEnd() + 1.0e-9) kept.back().setEnd(std::max(kept.back().getEnd(), piece.getEnd()));
        else kept.push_back(piece);
    }
    return kept;
}
bool keepsWhole(const std::vector<juce::Range<double>>& kept, double partSeconds)
{
    return kept.size() == 1 && kept.front().getStart() <= 1.0e-6 && kept.front().getEnd() >= partSeconds - 1.0e-6;
}

namespace
{
double clamped(juce::PropertiesFile& p, const char* key, double fallback, double low, double high)
{
    return juce::jlimit(low, high, p.getDoubleValue(key, fallback));
}
}
NormaliseSettings loadNormalise(juce::PropertiesFile& p)
{
    NormaliseSettings s;
    s.mode = p.getIntValue("normaliseMode", 0) == 1 ? Mode::loudness : Mode::peak;
    s.peakTarget = clamped(p, "normalisePeakTarget", s.peakTarget, -30, 0);
    s.loudnessTarget = clamped(p, "normaliseLoudnessTarget", s.loudnessTarget, -40, -5);
    s.scope = p.getIntValue("normaliseScope", 0) == 1 ? Scope::together : Scope::each;
    return s;
}
void save(juce::PropertiesFile& p, const NormaliseSettings& s)
{
    p.setValue("normaliseMode", s.mode == Mode::loudness ? 1 : 0);
    p.setValue("normalisePeakTarget", s.peakTarget);
    p.setValue("normaliseLoudnessTarget", s.loudnessTarget);
    p.setValue("normaliseScope", s.scope == Scope::together ? 1 : 0);
    p.saveIfNeeded();
}
StripSettings loadStrip(juce::PropertiesFile& p)
{
    StripSettings s;
    s.thresholdDb = clamped(p, "stripThreshold", s.thresholdDb, -90, -10);
    s.minimumSilence = clamped(p, "stripMinimumSilence", s.minimumSilence, 0.01, 5);
    s.preRoll = clamped(p, "stripPreRoll", s.preRoll, 0, 1);
    s.postRoll = clamped(p, "stripPostRoll", s.postRoll, 0, 2);
    s.fadeIn = clamped(p, "stripFadeIn", s.fadeIn, 0, 0.5);
    s.fadeOut = clamped(p, "stripFadeOut", s.fadeOut, 0, 0.5);
    return s;
}
void save(juce::PropertiesFile& p, const StripSettings& s)
{
    p.setValue("stripThreshold", s.thresholdDb);
    p.setValue("stripMinimumSilence", s.minimumSilence);
    p.setValue("stripPreRoll", s.preRoll);
    p.setValue("stripPostRoll", s.postRoll);
    p.setValue("stripFadeIn", s.fadeIn);
    p.setValue("stripFadeOut", s.fadeOut);
    p.saveIfNeeded();
}
}
