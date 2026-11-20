#include "RenderExport.h"
#include <tracktion_engine/tracktion_engine.h>
#include <algorithm>
#include <cmath>

namespace composer::renderExport
{
namespace
{
const juce::Identifier mixId { "mix" }, sourcesId { "sources" }, rangeId { "range" }, tailId { "tail" }, realTimeId { "realTime" },
    formatId { "format" }, bitsId { "bits" }, rateId { "rate" }, kbpsId { "kbps" }, normaliseId { "normalise" }, peakId { "peak" },
    truePeakId { "truePeak" }, lufsId { "lufs" }, ceilingId { "ceiling" }, commonId { "common" }, ditherId { "dither" },
    folderId { "folder" }, patternId { "pattern" }, importId { "import" }, revealId { "reveal" };

template <typename E> E clampEnum(int value, E last) { return static_cast<E>(juce::jlimit(0, static_cast<int>(last), value)); }
}

juce::ValueTree Settings::toTree(const juce::Identifier& type) const
{
    juce::ValueTree tree(type);
    tree.setProperty(mixId, mix, nullptr);
    tree.setProperty(sourcesId, sources.joinIntoString("|"), nullptr);
    tree.setProperty(rangeId, static_cast<int>(range), nullptr);
    tree.setProperty(tailId, tailSeconds, nullptr);
    tree.setProperty(realTimeId, realTime, nullptr);
    tree.setProperty(formatId, static_cast<int>(format), nullptr);
    tree.setProperty(bitsId, bitDepth, nullptr);
    tree.setProperty(rateId, sampleRate, nullptr);
    tree.setProperty(kbpsId, mp3Kbps, nullptr);
    tree.setProperty(normaliseId, static_cast<int>(normalise), nullptr);
    tree.setProperty(peakId, peakTarget, nullptr);
    tree.setProperty(truePeakId, truePeak, nullptr);
    tree.setProperty(lufsId, lufsTarget, nullptr);
    tree.setProperty(ceilingId, ceiling, nullptr);
    tree.setProperty(commonId, commonGain, nullptr);
    tree.setProperty(ditherId, dither, nullptr);
    tree.setProperty(folderId, folder, nullptr);
    tree.setProperty(patternId, pattern, nullptr);
    tree.setProperty(importId, importTracks, nullptr);
    tree.setProperty(revealId, reveal, nullptr);
    return tree;
}

Settings Settings::fromTree(const juce::ValueTree& tree)
{
    Settings s;
    s.mix = tree.getProperty(mixId, s.mix);
    s.sources = juce::StringArray::fromTokens(tree[sourcesId].toString(), "|", "");
    s.sources.removeEmptyStrings();
    s.range = clampEnum(tree.getProperty(rangeId, 0), RangeKind::markers);
    s.tailSeconds = juce::jlimit(0.0, maximumTail, static_cast<double>(tree.getProperty(tailId, s.tailSeconds)));
    s.realTime = tree.getProperty(realTimeId, s.realTime);
    s.format = clampEnum(tree.getProperty(formatId, 0), Format::mp3);
    s.bitDepth = tree.getProperty(bitsId, s.bitDepth);
    if (s.bitDepth != 16 && s.bitDepth != 24 && s.bitDepth != 32) s.bitDepth = 24;
    s.sampleRate = tree.getProperty(rateId, 0.0);
    if (s.sampleRate != 0 && !rates.contains(juce::String(juce::roundToInt(s.sampleRate)))) s.sampleRate = 0;
    // The dialog's four rates; a stored value between them takes the next one up.
    const int stored = tree.getProperty(kbpsId, s.mp3Kbps);
    s.mp3Kbps = stored <= 128 ? 128 : stored <= 192 ? 192 : stored <= 256 ? 256 : 320;
    s.normalise = clampEnum(tree.getProperty(normaliseId, 0), Normalise::lufs);
    s.peakTarget = juce::jlimit(-24.0, 0.0, static_cast<double>(tree.getProperty(peakId, s.peakTarget)));
    s.truePeak = tree.getProperty(truePeakId, s.truePeak);
    s.lufsTarget = juce::jlimit(-36.0, -6.0, static_cast<double>(tree.getProperty(lufsId, s.lufsTarget)));
    s.ceiling = juce::jlimit(-12.0, 0.0, static_cast<double>(tree.getProperty(ceilingId, s.ceiling)));
    s.commonGain = tree.getProperty(commonId, s.commonGain);
    s.dither = tree.getProperty(ditherId, s.dither);
    s.folder = tree[folderId].toString();
    s.pattern = tree.getProperty(patternId, s.pattern).toString();
    if (s.pattern.trim().isEmpty()) s.pattern = Settings().pattern;
    s.importTracks = tree.getProperty(importId, s.importTracks);
    s.reveal = tree.getProperty(revealId, s.reveal);
    if (!bitDepthAllowed(s.format, s.bitDepth)) s.bitDepth = 24;
    return s;
}

juce::String extension(Format f)
{
    switch (f)
    {
        case Format::aiff: return ".aif";
        case Format::flac: return ".flac";
        case Format::mp3: return ".mp3";
        case Format::wav: break;
    }
    return ".wav";
}

juce::String formatName(Format f)
{
    switch (f)
    {
        case Format::aiff: return "AIFF";
        case Format::flac: return "FLAC";
        case Format::mp3: return "MP3";
        case Format::wav: break;
    }
    return "WAV";
}

bool bitDepthAllowed(Format f, int bits)
{
    if (f == Format::mp3) return true;
    if (f == Format::flac) return bits == 16 || bits == 24;
    return bits == 16 || bits == 24 || bits == 32;
}

bool ditherApplies(Format f, int bits) { return f != Format::mp3 && (bits == 16 || bits == 24); }

juce::String expand(const juce::String& pattern, const Tokens& t)
{
    auto name = pattern;
    name = name.replace("$project", t.project).replace("$range", t.range).replace("$source", t.source)
               .replace("$index", juce::String(t.index)).replace("$date", t.when.formatted("%Y-%m-%d"))
               .replace("$time", t.when.formatted("%H-%M"));
    // Characters a file name cannot hold become "_"; createLegalFileName drops them, so they are mapped first.
    juce::String legal;
    for (auto c : name) legal << (juce::String("\"#@,;:<>*^|?\\/").containsChar(c) || c < 32 ? juce::juce_wchar('_') : c);
    legal = legal.trim();
    while (legal.startsWithChar('.')) legal = legal.substring(1);
    return legal.isEmpty() ? juce::String("Render") : legal.substring(0, 200);
}

juce::File lameExecutable(const juce::String& configuredPath)
{
    juce::StringArray candidates;
    if (configuredPath.isNotEmpty() && juce::File::isAbsolutePath(configuredPath)) candidates.add(configuredPath);
    candidates.addArray({ "/opt/homebrew/bin/lame", "/usr/local/bin/lame", "/usr/bin/lame" });
    for (const auto& path : candidates)
        if (const juce::File f(path); f.existsAsFile()) return f;
    return {};
}

Measure measure(const juce::File& floatFile)
{
    Measure m;
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader(wav.createReaderFor(floatFile.createInputStream().release(), true));
    if (reader == nullptr) return m;
    const int channels = static_cast<int>(reader->numChannels), block = 8192;
    tracktion::LoudnessMeter meter;
    meter.prepare(reader->sampleRate, channels, block);
    juce::AudioBuffer<float> buffer(channels, block);
    for (juce::int64 at = 0; at < reader->lengthInSamples; at += block)
    {
        const auto n = static_cast<int>(std::min<juce::int64>(block, reader->lengthInSamples - at));
        reader->read(&buffer, 0, n, at, true, true);
        meter.process(buffer.getArrayOfReadPointers(), channels, n);
    }
    meter.flush();
    const auto r = meter.getReadings();
    m.samplePeakDb = r.samplePeakDb;
    m.truePeakDb = r.truePeakDb;
    m.integratedLufs = r.integratedLufs;
    return m;
}

std::vector<double> gainsFor(const Settings& s, const std::vector<Measure>& files, int reference)
{
    std::vector<double> gains(files.size(), 0.0);
    if (s.normalise == Normalise::off || files.empty()) return gains;
    constexpr float silent = tracktion::LoudnessMeter::silenceFloorDb + 1.0f;
    const bool peakMode = s.normalise == Normalise::peak;
    // The level a file is normalised by, and the peak its gain must keep under the ceiling.
    const auto level = [&](const Measure& m) { return peakMode ? (s.truePeak ? m.truePeakDb : m.samplePeakDb) : m.integratedLufs; };
    const auto peakOf = [&](const Measure& m) { return peakMode ? level(m) : m.truePeakDb; };
    const double target = peakMode ? s.peakTarget : s.lufsTarget, ceiling = peakMode ? s.peakTarget : s.ceiling;
    const auto own = [&](const Measure& m)
    {
        if (level(m) <= silent) return 0.0; // a silent file stays as it is
        auto gain = target - level(m);
        if (!peakMode && peakOf(m) > silent) gain = std::min(gain, ceiling - static_cast<double>(peakOf(m)));
        return gain;
    };
    if (!s.commonGain)
    {
        for (size_t i = 0; i < files.size(); ++i) gains[i] = own(files[i]);
        return gains;
    }
    auto ref = reference;
    if (ref < 0 || ref >= static_cast<int>(files.size()))
    {
        ref = 0;
        for (size_t i = 1; i < files.size(); ++i) if (level(files[i]) > level(files[static_cast<size_t>(ref)])) ref = static_cast<int>(i);
    }
    if (level(files[static_cast<size_t>(ref)]) <= silent) return gains;
    auto gain = target - level(files[static_cast<size_t>(ref)]);
    for (const auto& m : files)
        if (peakOf(m) > silent) gain = std::min(gain, ceiling - static_cast<double>(peakOf(m)));
    std::fill(gains.begin(), gains.end(), gain);
    return gains;
}

juce::Result finish(const juce::File& floatFile, const juce::File& target, const Settings& s, double gainDb,
                    const juce::File& lame, juce::uint32 seed)
{
    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatReader> reader(wav.createReaderFor(floatFile.createInputStream().release(), true));
    if (reader == nullptr) return juce::Result::fail("Could not read the rendered audio.");
    std::unique_ptr<juce::AudioFormat> format;
    switch (s.format)
    {
        case Format::aiff: format = std::make_unique<juce::AiffAudioFormat>(); break;
        case Format::flac: format = std::make_unique<juce::FlacAudioFormat>(); break;
        case Format::mp3:
            if (!lame.existsAsFile()) return juce::Result::fail("MP3 needs the LAME encoder.");
            format = std::make_unique<juce::LAMEEncoderAudioFormat>(lame);
            break;
        case Format::wav: format = std::make_unique<juce::WavAudioFormat>(); break;
    }
    const bool isFloat = s.format != Format::mp3 && s.bitDepth == 32;
    const int bits = s.format == Format::mp3 ? 16 : s.bitDepth;
    const int channels = static_cast<int>(reader->numChannels);
    auto options = juce::AudioFormatWriterOptions{}.withSampleRate(reader->sampleRate).withNumChannels(channels).withBitsPerSample(bits)
                       .withSampleFormat(isFloat ? juce::AudioFormatWriterOptions::SampleFormat::floatingPoint
                                                 : juce::AudioFormatWriterOptions::SampleFormat::integral);
    if (s.format == Format::mp3)
    {
        const auto index = format->getQualityOptions().indexOf(juce::String(s.mp3Kbps) + " Kb/s CBR");
        options = options.withQualityOptionIndex(std::max(0, index));
    }
    target.deleteFile();
    std::unique_ptr<juce::OutputStream> stream(target.createOutputStream().release());
    if (stream == nullptr) return juce::Result::fail("Could not write " + target.getFileName() + " (the file cannot be created).");
    auto writer = format->createWriterFor(stream, options);
    if (writer == nullptr) { stream.reset(); target.deleteFile(); return juce::Result::fail("Could not write " + target.getFileName() + " (no writer for " + juce::String(channels) + " channels at " + juce::String(reader->sampleRate) + " Hz)."); }

    const auto gain = static_cast<float>(juce::Decibels::decibelsToGain(gainDb, -200.0));
    const bool dither = s.dither && ditherApplies(s.format, s.bitDepth);
    // TPDF: two uniform draws of one step of the output word, summed (±1 LSB triangular).
    const float lsb = 1.0f / static_cast<float>(1 << (bits - 1));
    juce::Random random(static_cast<juce::int64>(seed));
    const int block = 8192;
    juce::AudioBuffer<float> buffer(channels, block);
    for (juce::int64 at = 0; at < reader->lengthInSamples; at += block)
    {
        const auto n = static_cast<int>(std::min<juce::int64>(block, reader->lengthInSamples - at));
        reader->read(&buffer, 0, n, at, true, true);
        if (gain != 1.0f) buffer.applyGain(0, n, gain);
        if (dither)
            for (int c = 0; c < channels; ++c)
            {
                auto* data = buffer.getWritePointer(c);
                for (int i = 0; i < n; ++i) data[i] += (random.nextFloat() - random.nextFloat()) * lsb;
            }
        if (!writer->writeFromAudioSampleBuffer(buffer, 0, n))
        {
            writer.reset();
            target.deleteFile();
            const bool full = target.getParentDirectory().getBytesFreeOnVolume() < 64 * 1024 * 1024;
            return juce::Result::fail("Could not write " + target.getFileName() + (full ? ": the disk is full." : "."));
        }
    }
    writer.reset(); // MP3: LAME runs on the temporary file here
    if (!target.existsAsFile() || target.getSize() == 0) { target.deleteFile(); return juce::Result::fail("Could not encode " + target.getFileName() + "."); }
    return juce::Result::ok();
}
}
