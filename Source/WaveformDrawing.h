#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_graphics/juce_graphics.h>
#include <algorithm>
#include <functional>
#include <map>
#include <memory>
#include <utility>
#include <vector>

// The filled, smoothed waveform shared by the arrangement's audio parts and the audio editor's lanes.
namespace composer::waveform
{
// The overview keeps one point per 256 samples: below that the file itself is read (D105).
inline constexpr double overviewSamplesPerPixel = 256.0;

// Each pixel column's lowest and highest value over [start, end) seconds.
using ColumnPeaks = std::function<std::pair<float, float>(double start, double end)>;

// Channels [first, last) of an overview, over seconds of its file.
inline ColumnPeaks thumbnailPeaks(const juce::AudioThumbnailBase& thumb, int first, int last)
{
    return [&thumb, first, last](double start, double end)
    {
        float least = 0.0f, most = 0.0f;
        for (int channel = first; channel < last; ++channel)
        {
            float lo = 0.0f, hi = 0.0f;
            thumb.getApproximateMinMax(start, end, channel, lo, hi);
            most = std::max(most, hi);
            least = std::min(least, lo);
        }
        return std::pair { least, most };
    };
}

// D105: the file's own samples over [fromSeconds, toSeconds) of the file, read once; the peaks are asked in
// seconds of the file.
inline ColumnPeaks filePeaks(juce::AudioFormatReader& reader, double fromSeconds, double toSeconds, int first, int last)
{
    const auto rate = reader.sampleRate;
    const auto start = static_cast<juce::int64>(std::floor(fromSeconds * rate));
    const auto end = static_cast<juce::int64>(std::ceil(toSeconds * rate)) + 1;
    const auto count = static_cast<int>(std::max<juce::int64>(0, end - start));
    auto buffer = std::make_shared<juce::AudioBuffer<float>>(static_cast<int>(reader.numChannels), std::max(1, count));
    buffer->clear();
    if (count > 0) reader.read(buffer.get(), 0, count, start, true, true);
    const auto channels = std::min(last, buffer->getNumChannels());
    return [buffer, start, rate, first, channels, count](double a, double b)
    {
        const auto i0 = std::clamp<juce::int64>(static_cast<juce::int64>(std::floor(a * rate)) - start, 0, count);
        const auto i1 = std::clamp<juce::int64>(std::max<juce::int64>(static_cast<juce::int64>(std::ceil(b * rate)) - start, i0 + 1), 0, count);
        float least = 0.0f, most = 0.0f;
        for (int channel = first; channel < channels; ++channel)
            if (i1 > i0)
            {
                const auto range = juce::FloatVectorOperations::findMinAndMax(buffer->getReadPointer(channel, static_cast<int>(i0)), static_cast<int>(i1 - i0));
                least = std::min(least, range.getStart());
                most = std::max(most, range.getEnd());
            }
        return std::pair { least, most };
    };
}

// Waveform refinement (2026-11-14, Smooth Waveform board, variant A): one filled, anti-aliased outline through each
// pixel column's peaks of `into` (which spans [from, to) seconds) instead of a 1-pixel min/max line per column, for
// the given columns. A max over the neighbouring columns before a 5-column average smooths the edge and keeps
// transients at their height (D105: the file's own peaks take a 5-column max, so a single-sample click keeps its
// full height). Values are scaled by zoom and flattened at the area's edge.
inline juce::Path smoothOutline(juce::Rectangle<int> into, juce::Range<int> columns, double from, double to,
                                float zoom, const ColumnPeaks& peaksOf, int peakRadius)
{
    constexpr int radius = 2;
    // Read a few columns past the visible ones so the smoothing at the clip edge matches its neighbours.
    const auto readStart = std::max(into.getX(), columns.getStart() - radius - peakRadius);
    const auto readEnd = std::min(into.getRight(), columns.getEnd() + radius + peakRadius);
    if (readEnd <= readStart) return {};
    const auto count = static_cast<size_t>(readEnd - readStart);
    const auto secondsPerPixel = (to - from) / into.getWidth();
    std::vector<float> high(count), low(count);
    for (size_t i = 0; i < count; ++i)
    {
        const auto start = from + (static_cast<int>(i) + readStart - into.getX()) * secondsPerPixel;
        const auto [least, most] = peaksOf(start, start + secondsPerPixel);
        high[i] = most;
        low[i] = -least;
    }
    const auto smooth = [count, peakRadius](std::vector<float>& values)
    {
        std::vector<float> peaks(count);
        for (size_t i = 0; i < count; ++i)
        {
            const auto lo = i >= static_cast<size_t>(peakRadius) ? i - static_cast<size_t>(peakRadius) : 0;
            const auto hi = std::min(count - 1, i + static_cast<size_t>(peakRadius));
            peaks[i] = *std::max_element(values.begin() + static_cast<std::ptrdiff_t>(lo), values.begin() + static_cast<std::ptrdiff_t>(hi) + 1);
        }
        for (size_t i = 0; i < count; ++i)
        {
            const auto lo = i >= radius ? i - radius : 0, hi = std::min(count - 1, i + radius);
            float sum = 0.0f;
            for (auto k = lo; k <= hi; ++k) sum += peaks[k];
            values[i] = sum / static_cast<float>(hi - lo + 1);
        }
    };
    smooth(high);
    smooth(low);
    const auto mid = into.getY() + into.getHeight() * 0.5f;
    const auto half = into.getHeight() * 0.5f;
    const auto edge = [&](size_t i, bool upper)
    {
        const auto value = juce::jlimit(0.0f, 1.0f, (upper ? high[i] : low[i]) * zoom) * half;
        // Silence still shows as a hairline across the centre.
        return juce::Point<float>(static_cast<float>(readStart + static_cast<int>(i)) + 0.5f, upper ? mid - std::max(value, 0.25f) : mid + std::max(value, 0.25f));
    };
    juce::Path outline;
    const auto trace = [&](bool upper)
    {
        // Quadratic segments through the midpoints between columns: a curve with no corners at the columns.
        for (size_t n = 0; n < count; ++n)
        {
            const auto i = upper ? n : count - 1 - n;
            const auto point = edge(i, upper);
            if (n == 0)
            {
                if (upper) outline.startNewSubPath(point);
                else outline.lineTo(point);
                continue;
            }
            if (n == count - 1) { outline.lineTo(point); continue; }
            const auto next = edge(upper ? i + 1 : i - 1, upper);
            outline.quadraticTo(point, (point + next) * 0.5f);
        }
    };
    trace(true);
    trace(false);
    outline.closeSubPath();
    return outline;
}

inline void fillSmooth(juce::Graphics& g, juce::Rectangle<int> into, juce::Rectangle<int> visible, double from, double to,
                       float zoom, const ColumnPeaks& peaksOf, int peakRadius)
{
    const auto columns = into.getHorizontalRange().getIntersectionWith(visible.getHorizontalRange());
    if (columns.isEmpty() || into.getHeight() < 2) return;
    g.fillPath(smoothOutline(into, columns, from, to, zoom, peaksOf, peakRadius));
}

// D105: a cached reader per file for the depths the overview cannot show; memory-mapped where the format allows
// (imported media is WAV/AIFF, D05). A file changed on disk since it was opened is opened again.
class SampleReaders
{
public:
    juce::AudioFormatReader* readerFor(const juce::File& file)
    {
        auto& source = sources[file.getFullPathName()];
        // Every audio part asks on every paint: the disk is asked at most twice a second per file.
        const auto now = juce::Time::getMillisecondCounterHiRes();
        if (now - source.checked < 500.0) return source.present ? source.reader.get() : nullptr;
        source.checked = now;
        source.present = file.existsAsFile();
        if (!source.present) return nullptr;
        if (source.reader == nullptr || source.modified != file.getLastModificationTime())
        {
            if (formats.getNumKnownFormats() == 0) formats.registerBasicFormats();
            source.reader.reset();
            source.modified = file.getLastModificationTime();
            if (auto* format = formats.findFormatForFileExtension(file.getFileExtension()))
                if (std::unique_ptr<juce::MemoryMappedAudioFormatReader> mapped { format->createMemoryMappedReader(file) }; mapped && mapped->mapEntireFile())
                    source.reader = std::move(mapped);
            if (source.reader == nullptr) source.reader.reset(formats.createReaderFor(file));
        }
        return source.reader.get();
    }

private:
    struct Source { std::unique_ptr<juce::AudioFormatReader> reader; juce::Time modified; double checked = -1.0e9; bool present = false; };
    juce::AudioFormatManager formats;
    std::map<juce::String, Source> sources;
};
} // namespace composer::waveform
