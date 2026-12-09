#include "AudioQuantise.h"
#include <tracktion_engine/3rd_party/signalsmith-stretch/signalsmith-stretch.h>
#include <algorithm>
#include <array>
#include <limits>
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

juce::String stretchKey(const juce::String& sourceReference, const Plan& plan)
{
    if (std::abs(plan.ratio - 1.0) < 1.0e-9 && plan.mode == stretch::Mode::polyphonic && plan.pitch.empty())
        return warpKey(sourceReference, plan.markers);
    juce::String text = sourceReference;
    for (const auto& m : plan.markers) text << "|" << juce::String(m.source, 6) << ">" << juce::String(m.warp, 6);
    text << "|r" << juce::String(plan.ratio, 9) << "|" << stretch::idOf(plan.mode);
    if (plan.mode == stretch::Mode::rhythmic)
        for (const auto a : plan.attacks) text << "|a" << juce::String(a, 6);
    for (const auto& [at, semitones] : plan.pitch) text << "|p" << juce::String(at, 6) << ":" << semitones;
    return juce::String::toHexString(text.hashCode64());
}

juce::int64 stretchedLength(juce::int64 sourceSamples, double ratio)
{
    return std::max<juce::int64>(1, static_cast<juce::int64>(std::llround(static_cast<double>(sourceSamples) * ratio)));
}

namespace
{
// The played copy's time against the source: piecewise-linear through (source, output) seconds, from (0, 0) to
// (length, length × ratio), both sides strictly increasing.
struct OutputMap
{
    std::vector<std::pair<double, double>> points;
    double sourceAt(double out) const { return through(out, false); }
    double outAt(double source) const { return through(source, true); }
    // d source / d output where `out` plays (the speed the source is read at).
    double speedAt(double out) const
    {
        for (size_t i = 1; i < points.size(); ++i)
            if (out < points[i].second || i + 1 == points.size())
                return (points[i].first - points[i - 1].first) / std::max(1.0e-12, points[i].second - points[i - 1].second);
        return 1;
    }
    double through(double value, bool fromSource) const
    {
        const auto key = [fromSource](const std::pair<double, double>& p) { return fromSource ? p.first : p.second; };
        const auto other = [fromSource](const std::pair<double, double>& p) { return fromSource ? p.second : p.first; };
        size_t i = 1;
        while (i + 1 < points.size() && key(points[i]) <= value) ++i;
        const auto& a = points[i - 1];
        const auto& b = points[i];
        const auto span = key(b) - key(a);
        return span <= 0 ? other(a) : other(a) + (value - key(a)) * (other(b) - other(a)) / span;
    }
};
// The plan's map. Rhythmic plays each attack's window (spliceBefore … spliceAfter) at speed 1, so the stretcher's
// stream there is the source itself and the attack is neither smeared nor doubled; an attack without room for
// that keeps the plain map.
OutputMap outputMapOf(const std::vector<Marker>& markers, double length, double ratio, stretch::Mode mode, const std::vector<double>& attacks)
{
    OutputMap map;
    map.points.push_back({ 0.0, 0.0 });
    for (const auto& m : markers) map.points.push_back({ m.source, m.warp * ratio });
    map.points.push_back({ length, length * ratio });
    if (mode != stretch::Mode::rhythmic) return map;
    auto sorted = attacks;
    std::sort(sorted.begin(), sorted.end());
    const auto plain = map; // where each attack plays: the plan's map, not one already refined around earlier attacks
    for (const auto t : sorted)
    {
        const auto o = plain.outAt(t);
        const std::pair<double, double> low { t - spliceBefore, o - spliceBefore }, high { t + spliceAfter, o + spliceAfter };
        // The neighbours outside the window; only a point at the attack itself (its marker) may lie inside it.
        size_t below = 0, above = map.points.size() - 1;
        bool clear = true;
        for (size_t i = 0; i < map.points.size(); ++i)
        {
            const auto& p = map.points[i];
            if (p.first <= low.first) below = i;
            else if (p.first >= high.first) { above = i; break; }
            else if (std::abs(p.first - t) > minimumGap) { clear = false; break; }
        }
        const auto a = map.points[below], b = map.points[above];
        if (!clear || low.first < a.first + minimumGap || low.second < a.second + minimumGap
            || high.first > b.first - minimumGap || high.second > b.second - minimumGap) continue;
        // Before `above` first, so `below` keeps its index.
        map.points.insert(map.points.begin() + static_cast<std::ptrdiff_t>(above), high);
        map.points.insert(map.points.begin() + static_cast<std::ptrdiff_t>(below) + 1, low);
    }
    return map;
}

// One output sample of `in` (frames from `first`, all channels) at fractional source frame `position`, through a
// Blackman-windowed sinc low-passed below 1 / speed when the source is read faster than it was recorded.
void resampleAt(const juce::AudioBuffer<float>& in, juce::int64 first, double position, double speed, juce::AudioBuffer<float>& out, int index)
{
    constexpr int zeroCrossings = 16;
    const auto cutoff = std::min(1.0, 1.0 / std::max(speed, 1.0e-6));
    const auto half = static_cast<int>(std::ceil(zeroCrossings / cutoff));
    const auto centre = static_cast<juce::int64>(std::floor(position));
    double weights = 0;
    std::array<double, 8> sums {};
    const auto channels = std::min(in.getNumChannels(), static_cast<int>(sums.size()));
    for (auto n = centre - half + 1; n <= centre + half; ++n)
    {
        const auto x = position - static_cast<double>(n);
        const auto arg = juce::MathConstants<double>::pi * x * cutoff;
        const auto sinc = std::abs(arg) < 1.0e-9 ? 1.0 : std::sin(arg) / arg;
        const auto r = (x / half + 1.0) / 2.0; // 0 … 1 across the kernel
        if (r <= 0 || r >= 1) continue;
        const auto window = 0.42 - 0.5 * std::cos(juce::MathConstants<double>::twoPi * r) + 0.08 * std::cos(2 * juce::MathConstants<double>::twoPi * r);
        const auto w = sinc * window;
        weights += w;
        const auto i = n - first;
        if (i < 0 || i >= in.getNumSamples()) continue;
        for (int c = 0; c < channels; ++c) sums[static_cast<size_t>(c)] += w * in.getSample(c, static_cast<int>(i));
    }
    for (int c = 0; c < channels; ++c)
        out.setSample(c, index, weights > 0 ? static_cast<float>(sums[static_cast<size_t>(c)] / weights) : 0.0f);
}
}

bool renderStretch(const juce::File& source, const juce::File& destination, const Plan& plan,
                   const std::atomic<bool>& cancel, std::atomic<float>& progress, const Base& base)
{
    auto reader = readerFor(source);
    if (!reader || reader->lengthInSamples <= 0 || !(plan.ratio > 0) || reader->numChannels > 64) return false;
    const auto rate = reader->sampleRate;
    const auto channels = static_cast<int>(reader->numChannels);
    const auto sourceTotal = reader->lengthInSamples;
    const auto total = stretchedLength(sourceTotal, plan.ratio);
    const auto length = sourceTotal / rate;
    const auto markers = normalised(plan.markers, length);
    // D78: a transposed copy always goes through the stretcher, Tape too (its speed then becomes pitch).
    const auto pitched = !plan.pitch.empty();
    const auto tape = plan.mode == stretch::Mode::tape && !pitched;
    const auto pitchAt = [&plan](double seconds)
    {
        int semitones = 0;
        for (const auto& [at, value] : plan.pitch) { if (at > seconds) break; semitones = value; }
        return semitones;
    };
    const auto map = outputMapOf(markers, length, plan.ratio, plan.mode, plan.attacks);

    // Incremental: outside the range where the map changed the previous copy is already right. The rendered
    // stretch reaches `pad` past both ends and fades in and out over `blend` against the copy.
    std::unique_ptr<juce::AudioFormatReader> previous;
    const auto sameEngine = std::abs(base.ratio - plan.ratio) < 1.0e-9 && base.mode == plan.mode
                         && (plan.mode != stretch::Mode::rhythmic || base.attacks == plan.attacks) && base.pitch == plan.pitch;
    if (sameEngine && base.file.existsAsFile())
        if (auto r = readerFor(base.file); r && r->lengthInSamples == total && static_cast<int>(r->numChannels) == channels && r->sampleRate == rate)
            previous = std::move(r);
    juce::int64 from = 0, to = total;
    constexpr double pad = 0.25, blend = 0.01;
    const auto fadeSamples = static_cast<juce::int64>(std::llround(blend * rate));
    if (previous)
    {
        const auto [low, high] = changedRange(normalised(base.markers, length), markers, length);
        if (high <= low) { from = to = 0; }
        else
        {
            from = std::max<juce::int64>(0, static_cast<juce::int64>((low * plan.ratio - pad) * rate) / 512 * 512);
            to = std::min(total, static_cast<juce::int64>((high * plan.ratio + pad) * rate));
        }
    }

    // A fixed seed: above a 2× stretch the stretcher randomises phases, and a seed from std::random_device would
    // render the same plan differently each time (and an incremental render would blend against a different copy).
    constexpr long stretchSeed = 2;
    signalsmith::stretch::SignalsmithStretch<float> stretcher(stretchSeed);
    if (plan.mode == stretch::Mode::light) stretcher.presetCheaper(channels, static_cast<float>(rate));
    else stretcher.presetDefault(channels, static_cast<float>(rate));
    const auto inputLatency = stretcher.inputLatency(), outputLatency = stretcher.outputLatency();
    // The input sample the output at `out` plays, in the source.
    const auto sourceSample = [&](juce::int64 out) { return map.sourceAt(static_cast<double>(out) / rate) * rate; };
    juce::AudioBuffer<float> input(channels, 1), output(channels, 512), copied(channels, 512), original(channels, 512);
    juce::int64 fed = 0;
    // Rhythmic: the stretcher never hears the next attack (from its window on, the input is silent), so the attack
    // casts no pre-echo over the stretched notes before it; it starts again inside each attack's window.
    auto silentFrom = std::numeric_limits<juce::int64>::max();
    const auto readInput = [&](juce::int64 at, int count)
    {
        input.setSize(channels, std::max(1, count), false, false, true);
        input.clear();
        const auto first = std::max<juce::int64>(0, at);
        const auto end = std::min({ at + count, sourceTotal, std::max(first, silentFrom) });
        if (first < end)
            reader->read(&input, static_cast<int>(first - at), static_cast<int>(end - first), first, true, true);
    };

    // Attacks keep their own samples: around each marker (and each Rhythmic attack) the output is the source itself
    // (speed 1), blended into the stretched stream with short linear fades, so an attack is neither smeared nor moved.
    std::vector<std::pair<juce::int64, juce::int64>> splices; // (output sample, source sample)
    if (!tape && plan.mode != stretch::Mode::tape)
    {
        for (const auto& m : markers) splices.push_back({ std::llround(map.outAt(m.source) * rate), std::llround(m.source * rate) });
        if (plan.mode == stretch::Mode::rhythmic)
            for (const auto a : plan.attacks)
                if (a > 0 && a < length
                    && std::none_of(markers.begin(), markers.end(), [a](const Marker& m) { return std::abs(m.source - a) < minimumGap; }))
                    splices.push_back({ std::llround(map.outAt(a) * rate), std::llround(a * rate) });
        std::sort(splices.begin(), splices.end());
        // D78: an attack's own samples would sound at the written pitch where the part is transposed.
        std::erase_if(splices, [&](const auto& splice) { return pitchAt(static_cast<double>(splice.first) / rate) != 0; });
    }
    const auto before = static_cast<juce::int64>(std::llround(spliceBefore * rate)), after = static_cast<juce::int64>(std::llround(spliceAfter * rate));
    const auto fade = static_cast<juce::int64>(std::llround(spliceFade * rate));
    // A splice's window, where its own samples play at full weight: [first + fade, last − fade).
    const auto windowOf = [&](size_t m)
    {
        const auto at = splices[m].first;
        const auto lowLimit = m == 0 ? juce::int64(0) : (at + splices[m - 1].first) / 2;
        const auto highLimit = m + 1 == splices.size() ? total : (at + splices[m + 1].first) / 2;
        return std::pair { std::max(at - before, lowLimit), std::min(at + after, highLimit) };
    };
    // Where the input goes silent for a stream started at output `p`: the next window starting after p.
    const auto silenceAfter = [&](juce::int64 p)
    {
        if (plan.mode != stretch::Mode::rhythmic) return std::numeric_limits<juce::int64>::max();
        for (size_t m = 0; m < splices.size(); ++m)
            if (windowOf(m).first > p) return splices[m].second - (splices[m].first - windowOf(m).first) + fade;
        return std::numeric_limits<juce::int64>::max();
    };
    // Rhythmic restarts: a block boundary inside each window's full-weight part, where the stream is not heard.
    std::vector<juce::int64> restarts;
    if (plan.mode == stretch::Mode::rhythmic)
        for (size_t m = 0; m < splices.size(); ++m)
        {
            const auto [first, last] = windowOf(m);
            const auto boundary = (first + fade + 511) / 512 * 512;
            if (boundary < last - fade && boundary > from && boundary < to) restarts.push_back(boundary);
        }
    // Primes the stretcher with the input output `at` depends on, so output `at` is input sourceSample(at).
    const auto prime = [&](juce::int64 at)
    {
        stretcher.reset();
        silentFrom = silenceAfter(at);
        const auto start = static_cast<juce::int64>(std::llround(sourceSample(at)));
        const auto firstRate = (sourceSample(at + outputLatency) - sourceSample(at)) / outputLatency;
        const auto seek = static_cast<int>(std::ceil(inputLatency + firstRate * outputLatency));
        readInput(start, seek);
        stretcher.outputSeek(input.getArrayOfReadPointers(), seek);
        fed = start + seek;
    };
    if (to > from && !tape) prime(from);
    const auto spliceAttacks = [&](juce::int64 out, int block)
    {
        for (size_t m = 0; m < splices.size(); ++m)
        {
            const auto at = splices[m].first;
            // A window never reaches past the neighbouring splices' midpoints.
            const auto lowLimit = m == 0 ? juce::int64(0) : (at + splices[m - 1].first) / 2;
            const auto highLimit = m + 1 == splices.size() ? total : (at + splices[m + 1].first) / 2;
            const auto lo = std::max({ at - before, lowLimit, out }), hi = std::min({ at + after, highLimit, out + block });
            if (hi <= lo) continue;
            const auto first = std::max(at - before, lowLimit), last = std::min(at + after, highLimit);
            const auto shift = splices[m].second - at;
            original.clear();
            const auto readFrom = lo + shift;
            if (readFrom >= 0 && readFrom < sourceTotal)
                reader->read(&original, 0, static_cast<int>(std::min<juce::int64>(hi - lo, sourceTotal - readFrom)), readFrom, true, true);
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
    // Tape: each output sample reads the source where the map puts it, at the speed it is read there.
    juce::AudioBuffer<float> window(channels, 1);
    const auto resampleBlock = [&](juce::int64 out, int block)
    {
        const auto p0 = sourceSample(out), p1 = sourceSample(out + block);
        auto fastest = 1.0;
        for (const auto s : { map.speedAt(out / rate), map.speedAt((out + block) / rate) }) fastest = std::max(fastest, s);
        for (size_t i = 1; i < map.points.size(); ++i)
            if (map.points[i].second * rate > out && map.points[i - 1].second * rate < out + block)
                fastest = std::max(fastest, map.speedAt(map.points[i - 1].second));
        const auto reach = static_cast<juce::int64>(std::ceil(16 * fastest)) + 2;
        const auto first = static_cast<juce::int64>(std::floor(std::min(p0, p1))) - reach;
        const auto count = static_cast<int>(static_cast<juce::int64>(std::ceil(std::max(p0, p1))) + reach - first);
        window.setSize(channels, std::max(1, count), false, false, true);
        window.clear();
        const auto readFirst = std::max<juce::int64>(0, first), readLast = std::min<juce::int64>(sourceTotal, first + count);
        if (readLast > readFirst)
            reader->read(&window, static_cast<int>(readFirst - first), static_cast<int>(readLast - readFirst), readFirst, true, true);
        for (int i = 0; i < block; ++i)
        {
            const auto at = out + i;
            resampleAt(window, first, sourceSample(at), map.speedAt(at / rate), output, i);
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
        if (tape) resampleBlock(out, block);
        else
        {
            if (std::binary_search(restarts.begin(), restarts.end(), out)) prime(out);
            // D78: the block is cut where the transposition changes, so each piece plays at its own pitch.
            for (int done = 0; done < block;)
            {
                const auto at = out + done;
                int length = block - done;
                for (const auto& [change, value] : plan.pitch)
                    if (const auto sample = static_cast<juce::int64>(std::llround(change * rate)); sample > at && sample < out + block)
                    {
                        length = static_cast<int>(sample - at);
                        break;
                    }
                if (pitched)
                {
                    // Tape plays its speed as pitch: d source / d output above 1 sounds higher.
                    const auto middle = (static_cast<double>(at) + length / 2.0) / rate;
                    const auto tapeShift = plan.mode == stretch::Mode::tape ? 12.0 * std::log2(std::max(1.0e-6, map.speedAt(middle))) : 0.0;
                    stretcher.setTransposeSemitones(static_cast<float>(pitchAt(static_cast<double>(at) / rate) + tapeShift));
                }
                // Keep the input `inputLatency` ahead of where the output's latency puts it.
                const auto target = std::max(fed, static_cast<juce::int64>(std::llround(sourceSample(at + length + outputLatency) + inputLatency)));
                const auto count = static_cast<int>(target - fed);
                readInput(fed, count);
                float* pieces[64];
                const auto channelsUsed = std::min(channels, 64);
                for (int c = 0; c < channelsUsed; ++c) pieces[c] = output.getWritePointer(c, done);
                stretcher.process(input.getArrayOfReadPointers(), count, pieces, length);
                fed = target;
                done += length;
            }
            spliceAttacks(out, block);
        }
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

bool renderWarp(const juce::File& source, const juce::File& destination, const std::vector<Marker>& markers,
                const std::atomic<bool>& cancel, std::atomic<float>& progress, const Base& base)
{
    return renderStretch(source, destination, { markers }, cancel, progress, base);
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
