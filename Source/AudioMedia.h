#pragma once
#include <juce_audio_formats/juce_audio_formats.h>
#include <atomic>
#include <vector>

// D05: audio files brought into a document. Probing and the import job never touch Tracktion: the
// session turns their results into parts on the message thread.
namespace composer::audioMedia
{
// Formats the importer and the Browser's Audio segment list.
bool listed(const juce::File&);
// WAV, AIFF and CAF are copied byte for byte; every other listed format is decoded to 32-bit float WAV.
bool copiedUnchanged(const juce::File&);
// The name a converted file gets: its stem with .wav.
juce::String storedName(const juce::File& source);

struct Probe
{
    juce::String reason; // empty when the file can be imported
    double seconds = 0, sampleRate = 0;
    int channels = 0;
    bool ok() const { return reason.isEmpty(); }
};
// Reads only the header. Refuses unlisted, unreadable, empty and more-than-stereo files.
Probe probe(juce::AudioFormatManager&, const juce::File&);
// A file name free in `folder` and not in `taken`: "Name.wav", "Name 2.wav", …
juce::String uniqueName(const juce::File& folder, const juce::String& wanted, const juce::StringArray& taken = {});

// Copies or converts files into a media folder on its own thread. Every file is written under a hidden
// temporary name and renamed when complete, so a cancelled or failed file never appears half written.
// A source whose content is already in the folder (same size and content hash for a copy, the same source
// hash recorded in a converted WAV) is reused instead of written again.
class ImportJob : private juce::Thread
{
public:
    enum class Stage { waiting, copying, converting, done, failed };
    struct Outcome
    {
        juce::String fileName; // inside the destination folder, once done
        juce::String error;
        bool reused = false;
    };
    ImportJob(juce::AudioFormatManager&, const juce::File& destination, std::vector<juce::File> sources);
    ~ImportJob() override; // an unfinished job is cancelled and removes what it wrote
    void start() { startThread(); }
    // Stops at the next block and deletes every file this job created.
    void cancel();
    bool finished() const { return done.load(std::memory_order_acquire); }
    bool cancelled() const { return cancelRequested.load(); }
    size_t size() const { return sources.size(); }
    const juce::File& source(size_t i) const { return sources[i]; }
    Stage stage(size_t i) const { return states[i].stage.load(); }
    float progress(size_t i) const { return states[i].progress.load(); }
    // Valid once finished().
    const std::vector<Outcome>& outcomes() const { return results; }
    // Deletes the files this job wrote (not reused ones); for a finished job whose result was dropped.
    void discardWritten();

private:
    struct State { std::atomic<Stage> stage { Stage::waiting }; std::atomic<float> progress { 0 }; };
    void run() override;
    Outcome importOne(size_t);
    bool copy(const juce::File& from, const juce::File& to, size_t);
    bool convert(const juce::File& from, const juce::File& to, const juce::String& sourceHash, size_t);
    juce::String reusable(const juce::File& source, const juce::String& hash) const;
    juce::AudioFormatManager& formats;
    juce::File folder;
    std::vector<juce::File> sources;
    std::vector<State> states;
    std::vector<Outcome> results;
    juce::StringArray taken;
    std::vector<juce::File> written;
    std::atomic<bool> done { false }, cancelRequested { false };
};
}
