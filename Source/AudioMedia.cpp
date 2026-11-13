#include "AudioMedia.h"

namespace composer::audioMedia
{
namespace
{
const juce::StringArray listedExtensions { "wav", "aif", "aiff", "caf", "mp3", "m4a", "aac", "flac", "ogg" };
const juce::StringArray unchangedExtensions { "wav", "aif", "aiff", "caf" };
// Recorded in a converted WAV, so importing the same source again finds the earlier conversion.
const juce::String sourceTag { "composer-source:" };
constexpr int blockSamples = 65536;

juce::String extensionOf(const juce::File& file) { return file.getFileExtension().trimCharactersAtStart(".").toLowerCase(); }
// 64-bit FNV-1a over the whole file, with its size: enough to recognise the same file imported again.
juce::String contentHash(const juce::File& file)
{
    juce::FileInputStream in(file);
    if (!in.openedOk()) return {};
    juce::uint64 hash = 14695981039346656037ull;
    juce::HeapBlock<juce::uint8> block(1 << 20);
    for (int got; (got = in.read(block, 1 << 20)) > 0;)
        for (int i = 0; i < got; ++i) hash = (hash ^ block[i]) * 1099511628211ull;
    return juce::String::toHexString(static_cast<juce::int64>(hash)) + "-" + juce::String(file.getSize());
}
}

bool listed(const juce::File& file) { return listedExtensions.contains(extensionOf(file)); }
bool copiedUnchanged(const juce::File& file) { return unchangedExtensions.contains(extensionOf(file)); }
juce::String storedName(const juce::File& source)
{
    return copiedUnchanged(source) ? source.getFileName() : source.getFileNameWithoutExtension() + ".wav";
}

Probe probe(juce::AudioFormatManager& formats, const juce::File& file)
{
    Probe result;
    if (!file.existsAsFile()) { result.reason = "File not found"; return result; }
    if (!listed(file)) { result.reason = "Not an audio file"; return result; }
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(file));
    if (!reader) { result.reason = "Unreadable or unsupported audio file"; return result; }
    result.channels = static_cast<int>(reader->numChannels);
    result.sampleRate = reader->sampleRate;
    result.seconds = reader->sampleRate > 0 ? static_cast<double>(reader->lengthInSamples) / reader->sampleRate : 0;
    if (result.channels > 2)
        result.reason = juce::String(result.channels) + " channels: only mono and stereo files import";
    else if (result.channels < 1 || result.seconds <= 0)
        result.reason = "The file holds no audio";
    return result;
}

juce::String uniqueName(const juce::File& folder, const juce::String& wanted, const juce::StringArray& taken)
{
    const bool dotted = wanted.containsChar('.');
    const auto stem = dotted ? wanted.upToLastOccurrenceOf(".", false, false) : wanted;
    const auto extension = dotted ? wanted.fromLastOccurrenceOf(".", true, false) : juce::String();
    for (int n = 1;; ++n)
    {
        const auto name = n == 1 ? wanted : stem + " " + juce::String(n) + extension;
        if (!folder.getChildFile(name).exists() && !taken.contains(name)) return name;
    }
}

ImportJob::ImportJob(juce::AudioFormatManager& f, const juce::File& destination, std::vector<juce::File> files)
    : juce::Thread("Composer audio import"), formats(f), folder(destination), sources(std::move(files)),
      states(sources.size()), results(sources.size())
{
}
ImportJob::~ImportJob()
{
    // A finished job's files belong to the document now; an unfinished one leaves nothing behind.
    const bool complete = finished() && !cancelRequested;
    cancelRequested = true;
    stopThread(10000);
    if (!complete) discardWritten();
}
void ImportJob::cancel()
{
    cancelRequested = true;
    stopThread(10000);
    discardWritten();
}
void ImportJob::discardWritten()
{
    for (const auto& file : written) file.deleteFile();
    written.clear();
}

void ImportJob::run()
{
    for (size_t i = 0; i < sources.size() && !threadShouldExit() && !cancelRequested; ++i)
        results[i] = importOne(i);
    done.store(true, std::memory_order_release);
}

juce::String ImportJob::reusable(const juce::File& source, const juce::String& hash) const
{
    for (const auto& entry : juce::RangedDirectoryIterator(folder, false, "*", juce::File::findFiles))
    {
        const auto candidate = entry.getFile();
        if (candidate.getFileName().startsWithChar('.')) continue;
        if (copiedUnchanged(source))
        {
            if (candidate.getSize() == source.getSize() && contentHash(candidate) == hash)
                return candidate.getFileName();
        }
        else if (extensionOf(candidate) == "wav")
        {
            std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(candidate));
            if (reader && reader->metadataValues[juce::WavAudioFormat::bwavDescription] == sourceTag + hash)
                return candidate.getFileName();
        }
    }
    return {};
}

ImportJob::Outcome ImportJob::importOne(size_t i)
{
    Outcome outcome;
    const auto& from = sources[i];
    const bool unchanged = copiedUnchanged(from);
    states[i].stage = unchanged ? Stage::copying : Stage::converting;
    if (!folder.createDirectory()) { outcome.error = "The project's Audio folder cannot be written"; states[i].stage = Stage::failed; return outcome; }
    const auto hash = contentHash(from);
    if (const auto existing = reusable(from, hash); existing.isNotEmpty())
    {
        outcome.fileName = existing;
        outcome.reused = true;
        states[i].progress = 1;
        states[i].stage = Stage::done;
        return outcome;
    }
    const auto name = uniqueName(folder, storedName(from), taken);
    const auto temporary = folder.getChildFile(".importing-" + juce::String::toHexString(juce::Random::getSystemRandom().nextInt64()) + "-" + name);
    const bool ok = unchanged ? copy(from, temporary, i) : convert(from, temporary, hash, i);
    if (!ok || cancelRequested || threadShouldExit() || !temporary.moveFileTo(folder.getChildFile(name)))
    {
        temporary.deleteFile();
        if (!cancelRequested && !threadShouldExit()) outcome.error = unchanged ? "The file could not be copied" : "The file could not be converted";
        states[i].stage = Stage::failed;
        return outcome;
    }
    taken.add(name);
    written.push_back(folder.getChildFile(name));
    outcome.fileName = name;
    states[i].progress = 1;
    states[i].stage = Stage::done;
    return outcome;
}

bool ImportJob::copy(const juce::File& from, const juce::File& to, size_t i)
{
    juce::FileInputStream in(from);
    juce::FileOutputStream out(to);
    if (!in.openedOk() || !out.openedOk()) return false;
    const auto total = std::max<juce::int64>(1, in.getTotalLength());
    juce::HeapBlock<char> block(1 << 20);
    juce::int64 copied = 0;
    while (!in.isExhausted())
    {
        if (threadShouldExit() || cancelRequested) return false;
        const auto got = in.read(block, 1 << 20);
        if (got < 0 || !out.write(block, static_cast<size_t>(got))) return false;
        copied += got;
        states[i].progress = static_cast<float>(copied) / static_cast<float>(total);
        if (got == 0) break;
    }
    out.flush();
    return out.getStatus().wasOk() && copied == in.getTotalLength();
}

bool ImportJob::convert(const juce::File& from, const juce::File& to, const juce::String& sourceHash, size_t i)
{
    std::unique_ptr<juce::AudioFormatReader> reader(formats.createReaderFor(from));
    if (!reader || reader->numChannels < 1 || reader->numChannels > 2) return false;
    auto file = std::make_unique<juce::FileOutputStream>(to);
    if (!file->openedOk()) return false;
    std::unique_ptr<juce::OutputStream> stream = std::move(file);
    juce::WavAudioFormat wav;
    // 32-bit float keeps decoded peaks above 0 dBFS: nothing is clipped on the way in.
    auto writer = wav.createWriterFor(stream, juce::AudioFormatWriterOptions()
        .withSampleRate(reader->sampleRate).withNumChannels(static_cast<int>(reader->numChannels))
        .withBitsPerSample(32).withSampleFormat(juce::AudioFormatWriterOptions::SampleFormat::floatingPoint)
        .withMetadata(juce::WavAudioFormat::bwavDescription, sourceTag + sourceHash));
    if (!writer) return false;
    juce::AudioBuffer<float> buffer(static_cast<int>(reader->numChannels), blockSamples);
    const auto total = std::max<juce::int64>(1, reader->lengthInSamples);
    for (juce::int64 at = 0; at < reader->lengthInSamples; at += blockSamples)
    {
        if (threadShouldExit() || cancelRequested) return false;
        const auto count = static_cast<int>(std::min<juce::int64>(blockSamples, reader->lengthInSamples - at));
        if (!reader->read(&buffer, 0, count, at, true, true)) return false;
        if (!writer->writeFromAudioSampleBuffer(buffer, 0, count)) return false;
        states[i].progress = static_cast<float>(at + count) / static_cast<float>(total);
    }
    return writer->flush();
}
}
