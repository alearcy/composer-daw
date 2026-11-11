#include <tracktion_engine/tracktion_engine.h>
#include <cmath>
#include <atomic>
#include <chrono>
#include <iostream>
#include <stdexcept>

namespace te = tracktion;

void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

// Keep probe preferences and caches inside its disposable directory.
struct ProbeStorage : te::PropertyStorage
{
    explicit ProbeStorage(juce::File directory)
        : PropertyStorage("ComposerEngineProbe"), root(std::move(directory)) {}
    juce::File getAppPrefsFolder() override { return root; }
    juce::File getAppCacheFolder() override { return root; }
    juce::File root;
};

struct ProbeBehaviour : te::EngineBehaviour
{
    bool autoInitialiseDeviceManager() override { return false; }
    bool addSystemAudioIODeviceTypes() override { return false; }
    bool lengthOfOneBeatDependsOnTimeSignature() override { return false; }
};

struct ProbeFiles
{
    juce::File root = juce::File::getSpecialLocation(juce::File::tempDirectory)
                         .getChildFile("ComposerEngineProbe-" + juce::Uuid().toString());
    ProbeFiles() { require(root.createDirectory().wasOk(), "Create probe directory"); }
    ~ProbeFiles() { root.deleteRecursively(); }
};

void makeAudioFixture(const juce::File& file)
{
    constexpr int sampleRate = 48000;
    juce::AudioBuffer<float> audio(1, 4 * sampleRate);
    for (int i = 0; i < audio.getNumSamples(); ++i)
        audio.setSample(0, i, 0.25f * std::sin(juce::MathConstants<double>::twoPi * 440.0 * i / sampleRate));
    juce::WavAudioFormat format;
    std::unique_ptr<juce::OutputStream> output = file.createOutputStream();
    require(output != nullptr, "Create audio fixture stream");
    auto writer = format.createWriterFor(output, juce::AudioFormatWriterOptions()
        .withSampleRate(sampleRate).withNumChannels(1).withBitsPerSample(24));
    require(writer != nullptr && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()),
            "Write audio fixture");
}

int main()
{
    juce::ScopedJuceInitialiser_GUI initialiseJuce;
    try
    {
        ProbeFiles files;
        te::Engine engine(std::make_unique<ProbeStorage>(files.root), nullptr,
                          std::make_unique<ProbeBehaviour>());
        const auto editFile = files.root.getChildFile("Composition.tracktionedit");
        const auto audioFile = files.root.getChildFile("Reference.wav");
        makeAudioFixture(audioFile);
        juce::MemoryBlock originalAudio;
        require(audioFile.loadFileAsData(originalAudio), "Read original audio bytes");
        auto edit = te::createEmptyEdit(engine, editFile);
        require(edit != nullptr, "Create Edit");
        edit->tempoSequence.getTempo(0)->setBpm(120);
        edit->ensureNumberOfAudioTracks(3);
        auto tracks = te::getAudioTracks(*edit);
        require(tracks.size() == 3, "Create three tracks");
        tracks[0]->setName("Piano");
        tracks[1]->setName("Strings");
        tracks[2]->setName("Audio reference");
        auto piano = te::insertMIDIClip(*tracks[0], "Piano phrase",
            { te::TimePosition::fromSeconds(0), te::TimePosition::fromSeconds(4) });
        auto strings = te::insertMIDIClip(*tracks[1], "Strings phrase",
            { te::TimePosition::fromSeconds(0), te::TimePosition::fromSeconds(4) });
        require(piano != nullptr && strings != nullptr, "Insert two MIDI clips");
        auto& undo = edit->getUndoManager();
        undo.beginNewTransaction("Insert harmony");
        for (int pitch : { 60, 64, 67 })
            require(piano->getSequence().addNote(pitch, te::BeatPosition::fromBeats(0),
                te::BeatDuration::fromBeats(2), 80, 0, &undo) != nullptr, "Insert chord note");
        require(strings->getSequence().addNote(48, te::BeatPosition::fromBeats(0),
            te::BeatDuration::fromBeats(8), 64, 0, &undo) != nullptr, "Insert sustained note");
        require(piano->getSequence().getNumNotes() == 3 && strings->getSequence().getNumNotes() == 1,
                "Read inserted MIDI notes");
        undo.beginNewTransaction("Move chord");
        for (auto* note : piano->getSequence().getNotes())
            note->setStartAndLength(te::BeatPosition::fromBeats(1), te::BeatDuration::fromBeats(3), &undo);
        undo.beginNewTransaction();
        require(undo.undo(), "Undo chord movement");
        for (auto* note : piano->getSequence().getNotes())
            require(note->getStartBeat().inBeats() == 0 && note->getLengthBeats().inBeats() == 2,
                    "Restore chord timing with one undo");
        require(undo.redo(), "Redo chord movement");
        for (auto* note : piano->getSequence().getNotes())
            require(note->getStartBeat().inBeats() == 1 && note->getLengthBeats().inBeats() == 3,
                    "Redo chord timing");

        auto audio = te::insertWaveClip(*tracks[2], "Reference", audioFile,
            { .time = { te::TimePosition::fromSeconds(1), te::TimePosition::fromSeconds(3) } },
            te::DeleteExistingClips::no);
        require(audio != nullptr, "Insert trimmed audio clip");
        // Before the first save, the relative-path heuristic treats the edit filename as a folder.
        if (!editFile.existsAsFile())
            audio->getSourceFileReference().setToFile(audioFile, te::SourceFileReference::PathStyle::alwaysAbsolute, false);
        require(audio->getSourceFileReference().getFile() == audioFile, "Resolve media before first save");
        require(audio->getPosition().time.getStart().inSeconds() == 1
                    && audio->getPosition().time.getEnd().inSeconds() == 3, "Audio clip placement");
        require(te::EditFileOperations(*edit).writeToFile(editFile, false), "Save Edit to disk");
        audio = nullptr;
        piano = nullptr;
        strings = nullptr;
        tracks.clear();
        edit.reset();

        edit = te::loadEditFromFile(engine, editFile);
        require(edit != nullptr, "Reopen saved Edit");
        tracks = te::getAudioTracks(*edit);
        require(tracks.size() == 3 && tracks[0]->getName() == "Piano"
                    && tracks[1]->getName() == "Strings", "Restore arrangement tracks");
        auto* restoredPiano = dynamic_cast<te::MidiClip*>(tracks[0]->getClips()[0]);
        auto* restoredStrings = dynamic_cast<te::MidiClip*>(tracks[1]->getClips()[0]);
        auto* restoredAudio = dynamic_cast<te::WaveAudioClip*>(tracks[2]->getClips()[0]);
        require(restoredPiano && restoredStrings && restoredAudio, "Restore clip types");
        require(restoredPiano->getSequence().getNumNotes() == 3
                    && restoredStrings->getSequence().getNumNotes() == 1, "Restore MIDI note counts");
        const auto* sustained = restoredStrings->getSequence().getNote(0);
        require(sustained->getNoteNumber() == 48 && sustained->getStartBeat().inBeats() == 0
                    && sustained->getLengthBeats().inBeats() == 8 && sustained->getVelocity() == 64,
                "Preserve sustained second-part note");
        require(edit->tempoSequence.getTempo(0)->getBpm() == 120, "Restore project tempo");
        int index = 0;
        for (auto* note : restoredPiano->getSequence().getNotes())
        {
            const int expected[] { 60, 64, 67 };
            require(note->getNoteNumber() == expected[index++] && note->getStartBeat().inBeats() == 1
                        && note->getLengthBeats().inBeats() == 3 && note->getVelocity() == 80,
                    "Preserve pitch, start, duration and velocity");
        }
        if (restoredAudio->getSourceFileReference().getFile() != audioFile)
            std::cerr << "Audio expected: " << audioFile.getFullPathName()
                      << "\nAudio restored: " << restoredAudio->getSourceFileReference().getFile().getFullPathName()
                      << "\nStored reference: " << restoredAudio->getSourceFileReference().source.get() << '\n';
        require(restoredAudio->getSourceFileReference().getFile() == audioFile,
                "Restore original audio source");
        require(restoredAudio->getPosition().time.getStart().inSeconds() == 1
                    && restoredAudio->getPosition().time.getEnd().inSeconds() == 3,
                "Restore audio trim and placement");
        juce::MemoryBlock currentAudio;
        require(audioFile.loadFileAsData(currentAudio) && currentAudio == originalAudio,
                "Keep audio source unchanged");

        auto midi = restoredPiano->getSequence().exportToPlaybackMidiSequence(
            *restoredPiano, te::MidiList::TimeBase::seconds, false);
        int noteOns = 0, noteOffs = 0;
        for (int i = 0; i < midi.getNumEvents(); ++i)
        {
            const auto& message = midi.getEventPointer(i)->message;
            if (message.isNoteOn())
            {
                ++noteOns;
                require(std::abs(message.getTimeStamp() - 0.5) < 0.000001,
                        "MIDI note-on beat-to-seconds mapping");
            }
            if (message.isNoteOff())
            {
                ++noteOffs;
                // Tracktion advances playback note-offs by 100 us to order adjacent notes.
                require(std::abs(message.getTimeStamp() - (2.0 - 0.0001)) < 0.000001,
                        "MIDI note-off mapping including engine ordering nudge");
            }
        }
        require(noteOns == 3 && noteOffs == 3, "Generate complete MIDI playback events");

        te::Renderer::Parameters parameters(*edit);
        const auto renderedFile = files.root.getChildFile("Rendered.wav");
        parameters.destFile = renderedFile;
        parameters.time = { te::TimePosition::fromSeconds(0), te::TimePosition::fromSeconds(4) };
        parameters.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
        parameters.sampleRateForAudio = 48000;
        parameters.bitDepth = 24;
        parameters.usePlugins = false;
        parameters.useMasterPlugins = false;
        std::atomic<bool> renderFinished { false };
        bool renderSucceeded = false;
        auto render = te::EditRenderer::render(std::move(parameters), [&](auto result)
        {
            renderSucceeded = result.has_value();
            if (!renderSucceeded)
                std::cerr << "Render error: " << result.error() << '\n';
            renderFinished = true;
        });
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
        while (!renderFinished && std::chrono::steady_clock::now() < deadline)
            juce::MessageManager::getInstance()->runDispatchLoopUntil(10);
        require(renderFinished && renderSucceeded, "Render saved arrangement before deadline");
        render.reset();

        juce::WavAudioFormat format;
        std::unique_ptr<juce::AudioFormatReader> reader(format.createReaderFor(renderedFile.createInputStream().release(), true));
        require(reader != nullptr && reader->sampleRate == 48000 && reader->lengthInSamples == 4 * 48000,
                "Render expected sample rate and duration");
        juce::AudioBuffer<float> rendered(static_cast<int>(reader->numChannels), static_cast<int>(reader->lengthInSamples));
        require(reader->read(&rendered, 0, rendered.getNumSamples(), 0, true, true), "Read rendered audio");
        require(rendered.getRMSLevel(0, 0, 24000) < 0.000001f, "Silence before placed clip");
        require(rendered.getRMSLevel(0, 72000, 24000) > 0.05f, "Audible audio inside placed clip");
        require(rendered.getRMSLevel(0, 168000, 24000) < 0.000001f, "Silence after trimmed clip");
        std::cout << "PASS: Tracktion Edit, MIDI edits, undo/redo, audio placement, save/reopen, MIDI events, offline audio render\n";
        std::cout << "NOT VERIFIED: live playback, hardware MIDI, piano-roll UI, Windows\n";
        return 0;
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
