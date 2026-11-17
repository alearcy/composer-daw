#include "AudioQuantise.h"
#include <tracktion_engine/3rd_party/signalsmith-stretch/signalsmith-stretch.h>
#include <algorithm>
#include <cmath>
#include <memory>

namespace composer::audioQuantise
{
namespace
{
constexpr int hop = 128, frame = 512;
constexpr double minimumSpacing = 0.03;
constexpr double spliceBefore = 0.008, spliceAfter = 0.040, spliceFade = 0.003;

std::unique_ptr<juce::AudioFormatReader> readerFor(const juce::File& file)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    return std::unique_ptr<juce::AudioFormatReader>(formats.createReaderFor(file));
}
}

// ---- Onsets -------------------------------------------------------------------------------------

std::vector<Onset> detectOnsets(const juce::AudioBuffer<float>& audio, double sampleRate)
{
    std::vector<Onset> found;
    const auto samples = audio.getNumSamples(), channels = audio.getNumChannels();
    if (samples < frame || channels == 0 || sampleRate <= 0) return found;
    // The mono sum and its first difference, which weighs attacks (broadband) over sustained low notes.
    std::vector<float> mono(static_cast<size_t>(samples), 0.0f);
    for (int c = 0; c < channels; ++c)
    {
        const auto* data = audio.getReadPointer(c);
        for (int i = 0; i < samples; ++i) mono[static_cast<size_t>(i)] += data[i];
    }
    const auto frames = (samples - frame) / hop + 1;
    std::vector<double> energy(static_cast<size_t>(frames));
    double peak = 0;
    for (int k = 0; k < frames; ++k)
    {
        double sum = 0;
        for (int i = k * hop + 1; i < k * hop + frame; ++i)
        {
            const double d = mono[static_cast<size_t>(i)] - 0.5 * mono[static_cast<size_t>(i - 1)];
            sum += d * d;
        }
        energy[static_cast<size_t>(k)] = sum / frame;
        peak = std::max(peak, energy[static_cast<size_t>(k)]);
    }
    if (peak <= 0) return found;
    // A 6 dB rise in a frame within 60 dB of the loudest: soft enough for ghost notes, which the threshold then
    // keeps or drops.
    const auto rise = 6.0;
    const auto floor = peak * std::pow(10.0, -60.0 / 10.0);
    const auto db = [](double e) { return 10.0 * std::log10(e + 1.0e-12); };
    std::vector<double> flux(static_cast<size_t>(frames), 0.0);
    for (int k = 4; k < frames; ++k)
    {
        const auto before = (energy[static_cast<size_t>(k - 4)] + energy[static_cast<size_t>(k - 3)] + energy[static_cast<size_t>(k - 2)]) / 3.0;
        const auto now = energy[static_cast<size_t>(k)];
        if (now >= floor) flux[static_cast<size_t>(k)] = std::max(0.0, db(now) - db(before));
    }
    for (int k = 1; k + 1 < frames; ++k)
    {
        const auto f = flux[static_cast<size_t>(k)];
        if (f < rise) continue;
        bool isPeak = true;
        for (int j = std::max(0, k - 3); j <= std::min(frames - 1, k + 3) && isPeak; ++j)
            if (j != k && (flux[static_cast<size_t>(j)] > f || (j < k && flux[static_cast<size_t>(j)] == f))) isPeak = false;
        if (!isPeak) continue;
        // The first sample of the rise: scanning from two frames back, the first one above a tenth of the
        // attack's peak, after which it stays loud for a millisecond.
        const auto searchFrom = std::max(0, k * hop - frame), searchTo = std::min(samples, k * hop + 2 * frame);
        float attackPeak = 0;
        for (int i = searchFrom; i < searchTo; ++i) attackPeak = std::max(attackPeak, std::abs(mono[static_cast<size_t>(i)]));
        int onset = k * hop;
        for (int i = searchFrom; i < searchTo; ++i)
            if (std::abs(mono[static_cast<size_t>(i)]) > 0.1f * attackPeak) { onset = i; break; }
        const auto seconds = onset / sampleRate;
        if (!found.empty() && seconds - found.back().seconds < minimumSpacing) continue;
        float level = 0;
        const auto peakTo = std::min(samples, onset + static_cast<int>(minimumSpacing * sampleRate));
        for (int c = 0; c < channels; ++c)
            level = std::max(level, audio.getMagnitude(c, onset, peakTo - onset));
        found.push_back({ seconds, level });
    }
    return found;
}

std::vector<Onset> detectOnsets(const juce::File& file, bool reversed, const std::atomic<bool>& cancel)
{
    auto reader = readerFor(file);
    if (!reader || reader->lengthInSamples <= 0 || reader->lengthInSamples > std::numeric_limits<int>::max()) return {};
    const auto length = static_cast<int>(reader->lengthInSamples);
    juce::AudioBuffer<float> audio(static_cast<int>(reader->numChannels), length);
    for (int at = 0; at < length; at += 65536)
    {
        if (cancel.load()) return {};
        reader->read(&audio, at, std::min(65536, length - at), at, true, true);
    }
    if (reversed) audio.reverse(0, length);
    auto onsets = detectOnsets(audio, reader->sampleRate);
    if (reversed)
    {
        const auto seconds = length / reader->sampleRate;
        for (auto& onset : onsets) onset.seconds = seconds - onset.seconds;
        std::reverse(onsets.begin(), onsets.end());
    }
    return onsets;
}

// ---- Warp map -----------------------------------------------------------------------------------

std::vector<Marker> normalised(std::vector<Marker> markers, double length)
{
    std::stable_sort(markers.begin(), markers.end(), [](const Marker& a, const Marker& b) { return a.source < b.source; });
    std::vector<Marker> kept;
    Marker previous;
    for (const auto& m : markers)
    {
        if (!std::isfinite(m.source) || !std::isfinite(m.warp)) continue;
        if (m.source < previous.source + minimumGap || m.warp < previous.warp + minimumGap) continue;
        if (m.source > length - minimumGap || m.warp > length - minimumGap) continue;
        kept.push_back(m);
        previous = m;
    }
    return kept;
}

namespace
{
double mapThrough(const std::vector<Marker>& markers, double length, double value, bool toWarp)
{
    Marker from, to { length, length };
    for (const auto& m : markers)
    {
        if ((toWarp ? m.source : m.warp) <= value) from = m;
        else { to = m; break; }
    }
    const auto a0 = toWarp ? from.source : from.warp, a1 = toWarp ? to.source : to.warp;
    const auto b0 = toWarp ? from.warp : from.source, b1 = toWarp ? to.warp : to.source;
    if (a1 - a0 <= 0) return b0 + (value - a0);
    return b0 + (value - a0) * (b1 - b0) / (a1 - a0);
}
}
double warpOf(const std::vector<Marker>& markers, double length, double source) { return mapThrough(markers, length, source, true); }
double sourceOf(const std::vector<Marker>& markers, double length, double warp) { return mapThrough(markers, length, warp, false); }

juce::String warpKey(const juce::String& sourceReference, const std::vector<Marker>& markers)
{
    juce::String text = sourceReference;
    for (const auto& m : markers) text << "|" << juce::String(m.source, 6) << ">" << juce::String(m.warp, 6);
    return juce::String::toHexString(text.hashCode64());
}

std::pair<double, double> changedRange(const std::vector<Marker>& before, const std::vector<Marker>& after, double length)
{
    // The difference of two piecewise-linear maps is linear between their joint breakpoints: compare there.
    std::vector<double> points { 0.0, length };
    for (const auto* list : { &before, &after })
        for (const auto& m : *list) points.push_back(m.warp);
    std::sort(points.begin(), points.end());
    const auto differs = [&](double w) { return std::abs(sourceOf(before, length, w) - sourceOf(after, length, w)) > 1.0e-9; };
    double low = length, high = 0;
    for (size_t i = 0; i + 1 < points.size(); ++i)
    {
        const auto a = points[i], b = points[i + 1];
        if (b - a <= 0) continue;
        if (differs(a) || differs(b) || differs((a + b) / 2)) { low = std::min(low, a); high = std::max(high, b); }
    }
    return { low, high };
}

bool renderWarp(const juce::File& source, const juce::File& destination, const std::vector<Marker>& markers,
                const std::atomic<bool>& cancel, std::atomic<float>& progress, const Base& base)
{
    auto reader = readerFor(source);
    if (!reader || reader->lengthInSamples <= 0) return false;
    const auto rate = reader->sampleRate;
    const auto channels = static_cast<int>(reader->numChannels);
    const auto total = reader->lengthInSamples;
    const auto length = total / rate;
    const auto map = normalised(markers, length);

    // Incremental: outside the range where the map changed the previous copy is already right. The rendered
    // stretch reaches `pad` past both ends and fades in and out over `blend` against the copy.
    std::unique_ptr<juce::AudioFormatReader> previous;
    if (base.file.existsAsFile())
        if (auto r = readerFor(base.file); r && r->lengthInSamples == total && static_cast<int>(r->numChannels) == channels && r->sampleRate == rate)
            previous = std::move(r);
    juce::int64 from = 0, to = total;
    constexpr double pad = 0.25, blend = 0.01;
    const auto fadeSamples = static_cast<juce::int64>(std::llround(blend * rate));
    if (previous)
    {
        const auto [low, high] = changedRange(normalised(base.markers, length), map, length);
        if (high <= low) { from = to = 0; }
        else
        {
            from = std::max<juce::int64>(0, static_cast<juce::int64>((low - pad) * rate) / 512 * 512);
            to = std::min(total, static_cast<juce::int64>((high + pad) * rate));
        }
    }

    signalsmith::stretch::SignalsmithStretch<float> stretch;
    stretch.presetDefault(channels, static_cast<float>(rate));
    const auto inputLatency = stretch.inputLatency(), outputLatency = stretch.outputLatency();
    // The input sample the output at `out` plays, in the source.
    const auto sourceSample = [&](juce::int64 out) { return sourceOf(map, length, out / rate) * rate; };
    juce::AudioBuffer<float> input(channels, 1), output(channels, 512), copied(channels, 512), original(channels, 512);
    juce::int64 fed = 0;
    const auto readInput = [&](juce::int64 at, int count)
    {
        input.setSize(channels, std::max(1, count), false, false, true);
        input.clear();
        const auto first = std::max<juce::int64>(0, at);
        if (first < total && at + count > 0)
            reader->read(&input, static_cast<int>(first - at), static_cast<int>(std::min<juce::int64>(at + count, total) - first), first, true, true);
    };
    if (to > from)
    {
        // Prime with the input the first rendered output depends on, so output `from` is input sourceSample(from).
        const auto start = static_cast<juce::int64>(std::llround(sourceSample(from)));
        const auto firstRate = (sourceSample(from + outputLatency) - sourceSample(from)) / outputLatency;
        const auto seek = static_cast<int>(std::ceil(inputLatency + firstRate * outputLatency));
        readInput(start, seek);
        stretch.outputSeek(input.getArrayOfReadPointers(), seek);
        fed = start + seek;
    }

    // Transients keep their own samples: around each marker the output is the source itself (ratio 1), blended
    // into the stretched stream with short linear fades, so an attack is neither smeared nor moved.
    const auto before = static_cast<juce::int64>(std::llround(spliceBefore * rate)), after = static_cast<juce::int64>(std::llround(spliceAfter * rate));
    const auto fade = static_cast<juce::int64>(std::llround(spliceFade * rate));
    const auto spliceAttacks = [&](juce::int64 out, int block)
    {
        for (size_t m = 0; m < map.size(); ++m)
        {
            const auto at = static_cast<juce::int64>(std::llround(map[m].warp * rate));
            // A window never reaches past the neighbouring markers' midpoints.
            const auto lowLimit = m == 0 ? juce::int64(0) : (at + static_cast<juce::int64>(std::llround(map[m - 1].warp * rate))) / 2;
            const auto highLimit = m + 1 == map.size() ? total : (at + static_cast<juce::int64>(std::llround(map[m + 1].warp * rate))) / 2;
            const auto lo = std::max({ at - before, lowLimit, out }), hi = std::min({ at + after, highLimit, out + block });
            if (hi <= lo) continue;
            const auto first = std::max(at - before, lowLimit), last = std::min(at + after, highLimit);
            const auto shift = static_cast<juce::int64>(std::llround(map[m].source * rate)) - at;
            original.clear();
            const auto readFrom = lo + shift;
            if (readFrom >= 0 && readFrom < total)
                reader->read(&original, 0, static_cast<int>(std::min<juce::int64>(hi - lo, total - readFrom)), readFrom, true, true);
            for (auto i = lo; i < hi; ++i)
            {
                const auto edge = std::min(i - first, last - 1 - i);
                const auto weight = fade <= 0 || edge >= fade ? 1.0f : static_cast<float>(edge) / static_cast<float>(fade);
                for (int c = 0; c < channels; ++c)
                {
                    auto* data = output.getWritePointer(c, static_cast<int>(i - out));
                    *data = *data * (1.0f - weight) + original.getSample(c, static_cast<int>(i - lo)) * weight;
                }
            }
        }
    };

    destination.deleteFile();
    std::unique_ptr<juce::OutputStream> stream(destination.createOutputStream().release());
    if (!stream) return false;
    juce::WavAudioFormat wav;
    auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions().withSampleRate(rate).withNumChannels(channels)
        .withBitsPerSample(32).withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint));
    if (!writer) return false;
    const auto fail = [&] { writer.reset(); destination.deleteFile(); return false; };
    for (juce::int64 out = 0; out < total; out += 512)
    {
        if (cancel.load()) return fail();
        const auto block = static_cast<int>(std::min<juce::int64>(512, total - out));
        if (previous) previous->read(&copied, 0, block, out, true, true);
        if (out + block <= from || out >= to)
        {
            // Unchanged here: the previous copy as it is.
            if (!writer->writeFromAudioSampleBuffer(copied, 0, block)) return fail();
            continue;
        }
        // Keep the input `inputLatency` ahead of where the output's latency puts it.
        const auto target = std::max(fed, static_cast<juce::int64>(std::llround(sourceSample(out + block + outputLatency) + inputLatency)));
        const auto count = static_cast<int>(target - fed);
        readInput(fed, count);
        stretch.process(input.getArrayOfReadPointers(), count, output.getArrayOfWritePointers(), block);
        fed = target;
        spliceAttacks(out, block);
        if (previous)
            for (int i = 0; i < block; ++i)
            {
                const auto at = out + i;
                const auto edge = std::min(at - from, to - 1 - at);
                const auto weight = at < from || at >= to ? 0.0f : edge >= fadeSamples ? 1.0f : static_cast<float>(edge) / static_cast<float>(fadeSamples);
                for (int c = 0; c < channels; ++c)
                    output.setSample(c, i, copied.getSample(c, i) * (1.0f - weight) + output.getSample(c, i) * weight);
            }
        if (!writer->writeFromAudioSampleBuffer(output, 0, block)) return fail();
        progress.store(static_cast<float>(out) / static_cast<float>(total));
    }
    writer.reset();
    progress.store(1.0f);
    return true;
}

// ---- Slice --------------------------------------------------------------------------------------

std::vector<Piece> slicePlan(double start, double end, const std::vector<double>& attacks, const std::vector<double>& targets,
                             double crossfade, double maximumStretch)
{
    std::vector<Piece> pieces;
    if (end <= start) return pieces;
    pieces.push_back({ start, end, 0, end - start, 0 });
    const auto room = 2 * crossfade;
    for (size_t i = 0; i < attacks.size() && i < targets.size(); ++i)
    {
        const auto cut = attacks[i] - crossfade;
        auto& last = pieces.back();
        if (cut < last.from + room || cut > end - room) continue;
        last.to = cut;
        last.length = cut - last.from;
        pieces.push_back({ cut, end, targets[i] - attacks[i], end - cut, crossfade });
    }
    // Close gaps and overlaps against the next piece's placed start.
    for (size_t i = 0; i + 1 < pieces.size(); ++i)
    {
        auto& piece = pieces[i];
        const auto natural = piece.to - piece.from;
        const auto wanted = pieces[i + 1].from + pieces[i + 1].shift - (piece.from + piece.shift);
        piece.length = wanted <= natural ? std::max(wanted, 0.001) : std::min(wanted, natural * maximumStretch);
    }
    return pieces;
}
}
