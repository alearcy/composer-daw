// E02: can Tracktion's built-in ARA 2 host drive Melodyne? See Specs/E02-ARA-Probe.md.
// Headless by default (ctest -R TracktionAra); `--gui` opens Melodyne's editor for the manual checks.
#include <tracktion_engine/tracktion_engine.h>
#include <atomic>
#include <chrono>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace te = tracktion;
using namespace juce; // Tracktion's example PluginWindow.h expects unqualified JUCE names.
#include "PluginWindow.h"

namespace
{
constexpr int skipped = 77; // Matches SKIP_RETURN_CODE in CMakeLists.txt.
constexpr double sampleRate = 44100.0;
const char* const melodynePath = "/Library/Audio/Plug-Ins/VST3/Melodyne.vst3";

void require(bool condition, const char* message)
{
    if (!condition)
        throw std::runtime_error(message);
}

double secondsSince(std::chrono::steady_clock::time_point start)
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
}

void pump(int milliseconds) { MessageManager::getInstance()->runDispatchLoopUntil(milliseconds); }

struct ProbeStorage : te::PropertyStorage
{
    explicit ProbeStorage(File directory) : PropertyStorage("ComposerAraProbe"), root(std::move(directory)) {}
    File getAppPrefsFolder() override { return root; }
    File getAppCacheFolder() override { return root; }
    File root;
};

struct HeadlessBehaviour : te::EngineBehaviour
{
    bool autoInitialiseDeviceManager() override { return false; }
    bool addSystemAudioIODeviceTypes() override { return false; }
};

struct ProbeFiles
{
    File root = File::getSpecialLocation(File::tempDirectory).getChildFile("ComposerAraProbe-" + Uuid().toString());
    ProbeFiles() { require(root.createDirectory().wasOk(), "Create probe directory"); }
    ~ProbeFiles() { root.deleteRecursively(); }
};

// Three sung-like notes (C4, E4, G4), 1.2 s each, so a pitch detector has unambiguous material.
void makePitchedFixture(const File& file)
{
    const double pitches[] { 261.63, 329.63, 392.00 };
    const int noteLength = static_cast<int>(1.2 * sampleRate), gap = static_cast<int>(0.1 * sampleRate);
    AudioBuffer<float> audio(1, static_cast<int>(4.0 * sampleRate));
    audio.clear();
    for (int note = 0; note < 3; ++note)
        for (int i = 0; i < noteLength; ++i)
        {
            const double t = i / sampleRate;
            const double envelope = jmin(1.0, t / 0.02, (noteLength - i) / (0.05 * sampleRate));
            double sample = 0;
            for (int harmonic = 1; harmonic <= 4; ++harmonic)
                sample += std::sin(MathConstants<double>::twoPi * pitches[note] * harmonic * t) / (harmonic * harmonic);
            audio.setSample(0, note * (noteLength + gap) + i, static_cast<float>(0.3 * envelope * sample));
        }
    WavAudioFormat format;
    std::unique_ptr<OutputStream> output = file.createOutputStream();
    require(output != nullptr, "Create audio fixture stream");
    auto writer = format.createWriterFor(output, AudioFormatWriterOptions()
        .withSampleRate(sampleRate).withNumChannels(1).withBitsPerSample(24));
    require(writer != nullptr && writer->writeFromAudioSampleBuffer(audio, 0, audio.getNumSamples()),
            "Write audio fixture");
}

// Scans only Melodyne, in process, and returns its ARA-capable description (empty name if none).
PluginDescription scanMelodyne(te::Engine& engine)
{
    auto& plugins = engine.getPluginManager();
    plugins.setUsesSeparateProcessForScanning(false);
    for (auto* format : plugins.pluginFormatManager.getFormats())
        if (format->getName() == "VST3")
        {
            OwnedArray<PluginDescription> found;
            plugins.knownPluginList.scanAndAddFile(melodynePath, true, found, *format);
        }
    for (const auto& description : plugins.getARACompatiblePlugDescriptions())
        if (description.name.containsIgnoreCase("Melodyne"))
            return description;
    return {};
}

te::WaveAudioClip::Ptr insertAraClip(te::Edit& edit, const File& audioFile, const File& editFile,
                                     const PluginDescription& melodyne)
{
    auto track = te::getAudioTracks(edit)[0];
    auto clip = te::insertWaveClip(*track, "Voice", audioFile,
        { .time = { te::TimePosition::fromSeconds(1), te::TimePosition::fromSeconds(5) } },
        te::DeleteExistingClips::no);
    require(clip != nullptr, "Insert audio clip");
    if (!editFile.existsAsFile()) // E01: relative media paths break before the first save.
        clip->getSourceFileReference().setToFile(audioFile, te::SourceFileReference::PathStyle::alwaysAbsolute, false);
    // Finding: with proxies on, an ARA clip still queues a stretch-proxy job whose TimeStretcher cannot
    // initialise in ARA mode (jassert at AudioClipBase.cpp:2141) and which stalls engine shutdown.
    clip->setUsesProxy(false);
    clip->araPluginDescription = melodyne;
    clip->setTimeStretchMode(te::TimeStretcher::ara);
    require(clip->isUsingARA(), "Clip accepts ARA mode");
    require(clip->setupARA(true), "Tracktion sets up the ARA document, audio source and playback region");
    return clip;
}

// Waits for analysed notes; returns how long it took. Throws on timeout.
double waitForNotes(te::ARAFileReader& proxy, double timeoutSeconds, int& numNotes, bool& sawAnalysis)
{
    const auto start = std::chrono::steady_clock::now();
    sawAnalysis = false;
    for (;;)
    {
        sawAnalysis = sawAnalysis || proxy.isAnalysingContent();
        auto notes = proxy.getAnalysedMIDISequence();
        numNotes = 0;
        for (int i = 0; i < notes.getNumEvents(); ++i)
            numNotes += notes.getEventPointer(i)->message.isNoteOn() ? 1 : 0;
        if (numNotes > 0 && !proxy.isAnalysingContent())
            return secondsSince(start);
        require(secondsSince(start) < timeoutSeconds, "Melodyne analysis returns notes before the timeout");
        pump(50);
    }
}

String describeNotes(te::ARAFileReader& proxy)
{
    StringArray names;
    auto notes = proxy.getAnalysedMIDISequence();
    for (int i = 0; i < notes.getNumEvents(); ++i)
        if (const auto& message = notes.getEventPointer(i)->message; message.isNoteOn())
            names.add(MidiMessage::getMidiNoteName(message.getNoteNumber(), true, true, 4)
                      + "@" + String(message.getTimeStamp(), 2));
    return names.joinIntoString(" ");
}

AudioBuffer<float> renderEdit(te::Engine& engine, te::Edit& edit, const File& destination, double seconds)
{
    destination.deleteFile();
    te::Renderer::Parameters parameters(edit);
    parameters.destFile = destination;
    parameters.time = { te::TimePosition::fromSeconds(0), te::TimePosition::fromSeconds(seconds) };
    parameters.audioFormat = engine.getAudioFileFormatManager().getWavFormat();
    parameters.sampleRateForAudio = sampleRate;
    parameters.bitDepth = 24;
    std::atomic<bool> finished { false };
    bool succeeded = false;
    auto render = te::EditRenderer::render(std::move(parameters), [&](auto result)
    {
        succeeded = result.has_value();
        if (!succeeded)
            std::cerr << "Render error: " << result.error() << '\n';
        finished = true;
    });
    const auto start = std::chrono::steady_clock::now();
    while (!finished && secondsSince(start) < 60)
        pump(10);
    require(finished && succeeded, "Offline render through Melodyne finishes");
    render.reset();
    WavAudioFormat format;
    std::unique_ptr<AudioFormatReader> reader(format.createReaderFor(destination.createInputStream().release(), true));
    require(reader != nullptr && reader->lengthInSamples == static_cast<int64>(seconds * sampleRate),
            "Render has the expected length");
    AudioBuffer<float> rendered(static_cast<int>(reader->numChannels), static_cast<int>(reader->lengthInSamples));
    require(reader->read(&rendered, 0, rendered.getNumSamples(), 0, true, true), "Read rendered audio");
    return rendered;
}

// Seconds of the first and last sample above the noise floor, or -1 when silent.
std::pair<double, double> signalBounds(const AudioBuffer<float>& audio)
{
    int first = -1, last = -1;
    for (int i = 0; i < audio.getNumSamples(); ++i)
        if (std::abs(audio.getSample(0, i)) > 0.01f)
        {
            first = first < 0 ? i : first;
            last = i;
        }
    return { first < 0 ? -1.0 : first / sampleRate, last < 0 ? -1.0 : last / sampleRate };
}

int runHeadless()
{
    if (!File(melodynePath).exists())
    {
        std::cout << "SKIPPED: Melodyne VST3 not installed at " << melodynePath << '\n';
        return skipped;
    }
    ProbeFiles files;
    te::Engine engine(std::make_unique<ProbeStorage>(files.root), nullptr, std::make_unique<HeadlessBehaviour>());
    const auto editFile = files.root.getChildFile("Ara.tracktionedit");
    const auto audioFile = files.root.getChildFile("Voice.wav");
    const auto renderFile = files.root.getChildFile("Rendered.wav");
    makePitchedFixture(audioFile);

    // 1. Melodyne is seen as ARA-capable.
    const auto melodyne = scanMelodyne(engine);
    require(melodyne.name.isNotEmpty() && melodyne.hasARAExtension, "Melodyne VST3 scans as an ARA plugin");
    std::cout << "1 PASS: " << melodyne.name << ' ' << melodyne.version << " (" << melodyne.pluginFormatName
              << ") has the ARA extension\n";

    // 2. The clip enters ARA mode; Tracktion only accepts ARA 2.0 final factories.
    auto edit = te::createEmptyEdit(engine, editFile);
    edit->tempoSequence.getTempo(0)->setBpm(120);
    edit->ensureNumberOfAudioTracks(1);
    auto clip = insertAraClip(*edit, audioFile, editFile, melodyne);
    auto proxy = clip->getARAProxy();
    require(proxy != nullptr && proxy->isValid() && proxy->getNumPlaybackRegions() >= 1,
            "ARA document, audio source and playback region exist");
    std::cout << "2 PASS: ARA 2 document " << proxy->getDocumentArchiveID() << ", "
              << proxy->getNumPlaybackRegions() << " playback region(s)\n";

    // 3. Analysis returns notes.
    int numNotes = 0;
    bool sawAnalysis = false;
    const auto analysisSeconds = waitForNotes(*proxy, 120, numNotes, sawAnalysis);
    std::cout << "3 PASS: " << numNotes << " note(s) after " << String(analysisSeconds, 2) << " s: "
              << describeNotes(*proxy) << '\n';

    // 4. Offline render through Melodyne.
    auto rendered = renderEdit(engine, *edit, renderFile, 8);
    auto bounds = signalBounds(rendered);
    require(bounds.first > 0.9 && bounds.first < 1.1 && bounds.second > 4.0, "Rendered clip is audible where it sits");
    std::cout << "4 PASS: render audible from " << String(bounds.first, 3) << " s to " << String(bounds.second, 3) << " s\n";

    // 5. Save, destroy, reopen.
    require(te::EditFileOperations(*edit).writeToFile(editFile, false), "Save Edit with ARA state");
    proxy = nullptr;
    clip = nullptr;
    edit.reset();
    edit = te::loadEditFromFile(engine, editFile);
    require(edit != nullptr, "Reopen saved Edit");
    clip = dynamic_cast<te::WaveAudioClip*>(te::getAudioTracks(*edit)[0]->getClips()[0]);
    require(clip != nullptr && clip->isUsingARA() && clip->setupARA(true), "Reopened clip is still in ARA mode");
    proxy = clip->getARAProxy();
    require(proxy != nullptr && proxy->isValid(), "Reopened ARA proxy is valid");
    int reopenedNotes = 0;
    bool reanalysed = false;
    const auto reopenSeconds = waitForNotes(*proxy, 120, reopenedNotes, reanalysed);
    require(reopenedNotes == numNotes, "Reopened document has the same notes");
    std::cout << "5 PASS: reopened with " << reopenedNotes << " note(s) after " << String(reopenSeconds, 2)
              << " s, analysis " << (reanalysed ? "ran again" : "restored from the archive") << '\n';

    // 6. Position and tempo reach Melodyne.
    clip->setStart(te::TimePosition::fromSeconds(2), false, true);
    pump(500);
    rendered = renderEdit(engine, *edit, renderFile, 10);
    bounds = signalBounds(rendered);
    require(bounds.first > 1.9 && bounds.first < 2.1, "Moved clip renders at its new position");
    std::cout << "6a PASS: moved clip renders from " << String(bounds.first, 3) << " s\n";
    edit->tempoSequence.getTempo(0)->setBpm(60);
    pump(500);
    require(proxy->isValid() && proxy->getNumPlaybackRegions() >= 1, "ARA document survives a tempo change");
    rendered = renderEdit(engine, *edit, renderFile, 14);
    bounds = signalBounds(rendered);
    require(bounds.first > 0, "Clip still renders after a tempo change");
    std::cout << "6b PASS: after 120 -> 60 bpm the clip sits at "
              << String(clip->getPosition().getStart().inSeconds(), 3) << " s and renders from "
              << String(bounds.first, 3) << " s to " << String(bounds.second, 3) << " s\n";

    proxy = nullptr;
    clip = nullptr;
    edit.reset();
    te::ARAFileReader::cleanUpOnShutdown();
    std::cout << "PASS: ARA 2 scan, document, analysis, offline render, save/reopen, move and tempo change\n";
    std::cout << "NOT VERIFIED HERE: Melodyne editor, audible pitch edit, live transport follow (run --gui)\n";
    return 0;
}

struct TransportWindow : DocumentWindow
{
    explicit TransportWindow(te::Edit& e) : DocumentWindow("Composer ARA Probe", Colours::darkgrey, closeButton), edit(e)
    {
        button.setClickingTogglesState(true);
        button.onClick = [this]
        {
            auto& transport = edit.getTransport();
            if (button.getToggleState()) transport.play(false); else transport.stop(false, false);
        };
        button.setSize(260, 60);
        setContentNonOwned(&button, true);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
    }
    void closeButtonPressed() override { MessageManager::getInstance()->stopDispatchLoop(); }
    te::Edit& edit;
    TextButton button { "Play / Stop (loop)" };
};

int runGui()
{
    require(File(melodynePath).exists(), "Melodyne VST3 is installed");
    Process::makeForegroundProcess();
    ProbeFiles files;
    te::Engine engine(std::make_unique<ProbeStorage>(files.root), std::make_unique<ExtendedUIBehaviour>(), nullptr);
    const auto editFile = files.root.getChildFile("Ara.tracktionedit");
    const auto audioFile = files.root.getChildFile("Voice.wav");
    makePitchedFixture(audioFile);
    const auto melodyne = scanMelodyne(engine);
    require(melodyne.name.isNotEmpty(), "Melodyne VST3 scans as an ARA plugin");
    auto edit = te::createEmptyEdit(engine, editFile);
    edit->tempoSequence.getTempo(0)->setBpm(120);
    edit->ensureNumberOfAudioTracks(1);
    auto clip = insertAraClip(*edit, audioFile, editFile, melodyne);
    int numNotes = 0;
    bool sawAnalysis = false;
    waitForNotes(*clip->getARAProxy(), 120, numNotes, sawAnalysis);
    auto& transport = edit->getTransport();
    transport.ensureContextAllocated();
    transport.setLoopRange({ te::TimePosition::fromSeconds(0), te::TimePosition::fromSeconds(6) });
    transport.looping = true;
    te::showARAWindow(*clip);
    {
        TransportWindow window(*edit);
        std::cout << "GUI: Melodyne editor open with " << numNotes << " note(s). Close the probe window to quit." << std::endl;
        MessageManager::getInstance()->runDispatchLoop();
    }
    transport.stop(false, true);
    te::hideARAWindow(*clip);
    clip = nullptr;
    edit.reset();
    te::ARAFileReader::cleanUpOnShutdown();
    return 0;
}
}

int main(int argc, char** argv)
{
    ScopedJuceInitialiser_GUI initialiseJuce;
    try
    {
        return argc > 1 && String(argv[1]) == "--gui" ? runGui() : runHeadless();
    }
    catch (const std::exception& error)
    {
        std::cerr << "FAIL: " << error.what() << '\n';
        return 1;
    }
}
