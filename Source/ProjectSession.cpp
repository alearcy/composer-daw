#include "ProjectSession.h"
#include "TrackDisable.h"
#include "AudioRecordQueue.h"
#include "SessionRecovery.h"
#include "TrackFilter.h"
#include "ChordPlayback.h"
#include "ChordInput.h"
#include "RandomColours.h"
#include "ArticulationValidation.h"
#include "AudioInputRouting.h"
#include "InputTrimPlugin.h"
#include "MidiChaseState.h"
#include "CountIn.h"
#include "StereoWidthPlugin.h"
#include "PartGainPlugin.h"
#include "ChannelMutePlugin.h"
#include "ParameterAction.h"
#include "RackModulatorNodes.h"
#include <ComposerStyle.h>
#include "AudioInputPermission.h"
#include "PluginWindow.h"
#include "PluginQuarantine.h"
#include "DocumentXml.h"
#include "ProjectPackage.h"
#include "AudioFades.h"
#include <array>
#include <map>
#include <cmath>
#include <tuple>
#include <utility>
#include <stdexcept>
#include <unordered_set>
#include "ProjectSessionHelpers.h"

namespace te = tracktion;
namespace composer
{
void remapRackReferences(juce::ValueTree, const te::EditItemID::IDMap&); // D59.5, D94
namespace
{
struct EditorStorage : te::PropertyStorage
{
    explicit EditorStorage(juce::File directory) : PropertyStorage("ComposerDAW"), root(std::move(directory))
    {
        const auto result = root.createDirectory();
        if (result.failed())
            throw std::runtime_error(result.getErrorMessage().toStdString());
    }
    juce::File getAppPrefsFolder() override { return root; }
    juce::File getAppCacheFolder() override { return root; }
    juce::File root;
};

// D58: a host header bar above the plugin's untouched editor; the content follows the editor's size.
class HeaderedEditor final : public juce::Component, private juce::ComponentListener
{
public:
    HeaderedEditor(std::unique_ptr<juce::Component> top, std::unique_ptr<juce::Component> body)
        : header(std::move(top)), editor(std::move(body))
    {
        addAndMakeVisible(*header);
        addAndMakeVisible(*editor);
        editor->addComponentListener(this);
        follow();
    }
    ~HeaderedEditor() override { editor->removeComponentListener(this); }
    void resized() override
    {
        header->setBounds(getLocalBounds().removeFromTop(height));
        editor->setTopLeftPosition(0, height);
    }
    static constexpr int height = 28;
    std::unique_ptr<juce::Component> header, editor;
private:
    void follow() { setSize(juce::jmax(editor->getWidth(), 320), editor->getHeight() + height); }
    void componentMovedOrResized(juce::Component&, bool, bool resizedNow) override { if (resizedNow) follow(); }
};

class InstrumentWindow : public PluginWindow
{
public:
    InstrumentWindow(te::Plugin& p, std::function<bool(const juce::KeyPress&)> forwardKey,
                     std::unique_ptr<juce::Component> header)
        : PluginWindow(p.getName(), style::colours::background, std::move(forwardKey)), plugin(p)
    {
        std::unique_ptr<juce::Component> editor = p.createEditor();
        if (!editor)
            if (auto* external = dynamic_cast<te::ExternalPlugin*>(&p))
                if (auto* instance = external->getAudioPluginInstance())
                    editor = std::make_unique<juce::GenericAudioProcessorEditor>(*instance);
        if (editor && header) setContentOwned(new HeaderedEditor(std::move(header), std::move(editor)), true);
        else if (editor) setContentOwned(editor.release(), true);
        centreWithSize(getWidth(), getHeight());
        setVisible(true);
    }
    ~InstrumentWindow() override { clearContentComponent(); }
    void closeButtonPressed() override { plugin.windowState->closeWindowExplicitly(); }
    // The header learns it is frontmost, so "Plugin: Sidechain…" commands act on this window.
    void activeWindowStatusChanged() override
    {
        if (isActiveWindow())
            if (auto* content = dynamic_cast<HeaderedEditor*>(getContentComponent()))
                content->header->postCommandMessage(1);
    }

private:
    te::Plugin& plugin;
};
struct EditorUI : te::UIBehaviour
{
    // Shared with the windows it creates, so a plugin window outliving a hook reset never dangles.
    std::shared_ptr<std::function<bool(const juce::KeyPress&)>> key
        = std::make_shared<std::function<bool(const juce::KeyPress&)>>();
    std::function<std::unique_ptr<juce::Component>(const juce::ValueTree&)> header;
    std::function<void(te::Plugin&)> shown;
    std::function<std::unique_ptr<juce::Component>(te::Plugin&)> embed; // D87: the ARA editor panel
    std::unique_ptr<juce::Component> createPluginWindow(te::PluginWindowState& state) override
    {
        if (auto* window = dynamic_cast<te::Plugin::WindowState*>(&state))
        {
            if (shown) shown(window->plugin);
            if (embed) if (auto embedded = embed(window->plugin)) return embedded;
            const auto forward = key;
            return std::make_unique<InstrumentWindow>(window->plugin,
                [forward](const juce::KeyPress& press) { return *forward && (*forward)(press); },
                header ? header(window->plugin.state) : nullptr);
        }
        return {};
    }
};

struct EditorBehaviour : te::EngineBehaviour
{
    bool autoInitialiseDeviceManager() override { return false; }
    bool addSystemAudioIODeviceTypes() override { return true; }
    bool lengthOfOneBeatDependsOnTimeSignature() override { return false; }
    bool shouldOpenAudioInputByDefault() override { return false; }
    // VST/AU scans run in App.cpp's --PluginScan child: a plugin that crashes or tears down off the
    // message thread (Magic7 VST3) takes down the child, not the composer's session.
    bool canScanPluginsOutOfProcess() override { return true; }
    // D88: a quarantined plugin is Tracktion's disabled plugin (no instance, state kept, its graph
    // node passes its input on); every other load goes through the load guard.
    PluginQuarantine* quarantine = nullptr;
    bool isPluginDisabled(const juce::String& id) override { return quarantine != nullptr && quarantine->contains(id); }
    bool shouldLoadPlugin(te::ExternalPlugin& plugin) override
    {
        if (!te::EngineBehaviour::shouldLoadPlugin(plugin)) return false;
        if (quarantine != nullptr && !quarantine->contains(plugin.getIdentifierString())) quarantine->willLoad(plugin);
        return true;
    }
    void doAdditionalInitialisation(te::ExternalPlugin& plugin) override { if (quarantine != nullptr) quarantine->didCreate(plugin); }
    // D106: a recorded take's file, in the package's Audio/ folder (the session decides the name).
    std::function<juce::File(te::Track&, const juce::String&)> recordingFile;
    juce::File getFileForNewAudioRecording(te::Track& track, const juce::String& extension) override
    {
        return recordingFile ? recordingFile(track, extension) : juce::File();
    }
    // D58: a muted source keeps feeding its sidechains; every other send stays silent while muted.
    bool shouldProcessAuxSendWhenTrackIsMuted(te::AuxSendPlugin& send) override { return sidechain::tagged(send.state); }
    // D28: controller segments ramp (and bend) in every sequence Tracktion builds to play or export a clip.
    juce::MidiMessageSequence createPlaybackMidiSequence(const te::MidiList& list, te::MidiClip& clip, te::MidiList::TimeBase timeBase, bool mpe) override
    {
        return controller::withRamps(list, clip, timeBase, te::MidiList::createDefaultPlaybackMidiSequence(list, clip, timeBase, mpe));
    }
    // D25 input trim is a project-local channel stage, not a bundled effect: Tracktion asks the
    // host behaviour for the plugin type it does not know, and the saved state round-trips.
    te::Plugin::Ptr createCustomPlugin(te::PluginCreationInfo info) override
    {
        const auto type = info.state[te::IDs::type].toString();
        if (type == inputTrim::xmlTypeName)
            return new inputTrim::InputTrimPlugin(std::move(info));
        if (type == stereoWidth::xmlTypeName)
            return new stereoWidth::StereoWidthPlugin(std::move(info));
        if (type == partGain::xmlTypeName)
            return new partGain::PartGainPlugin(std::move(info));
        if (type == channelMute::xmlTypeName)
            return new channelMute::ChannelMutePlugin(std::move(info));
        if (type == masterMono::xmlTypeName)
            return new masterMono::MasterMonoPlugin(std::move(info));
        if (rackNode::isModulatorType(type) || type == rackNode::morphType)
            return rackNode::createModulator(type, std::move(info));
        if (rackNode::isNativeType(type))
            return rackNode::create(type, std::move(info));
        return {};
    }
};
}

juce::String midiRoute(te::AudioTrack& track)
{
    if (auto* device = dynamic_cast<te::MidiOutputDevice*>(track.getOutput().getOutputDevice(false)))
        return device->getDeviceID();
    const auto id = track.getOutput().getOutputDeviceID();
    // Tracktion's native MIDI output IDs retain their type even while the device is absent.
    return id.startsWith("midiout_") ? id : juce::String();
}
double clipBeats(const te::Clip& clip)
{
    return clip.edit.tempoSequence.toBeats(clip.getPosition().time).getLength().inBeats();
}

bool validPartRange(te::Edit& edit, double start, double length)
{
    return std::isfinite(start) && std::isfinite(length) && start >= 0 && length > 0
        && start + length <= 1000000
        && edit.tempoSequence.toTime(te::BeatPosition::fromBeats(start + length)) <= te::Edit::getMaximumEditEnd();
}

// FX sends only: a D58 sidechain feed is never found, edited or removed through the sends API.
te::AuxSendPlugin* findAuxSend(te::AudioTrack& track, int bus)
{
    for (auto* plugin : track.pluginList)
        if (auto* send = dynamic_cast<te::AuxSendPlugin*>(plugin))
            if (send->getBusNumber() == bus && !sidechain::tagged(send->state))
                return send;
    return nullptr;
}

te::AuxReturnPlugin* findAuxReturn(te::AudioTrack& track)
{
    for (auto* plugin : track.pluginList)
        if (auto* ret = dynamic_cast<te::AuxReturnPlugin*>(plugin))
            return ret;
    return nullptr;
}

int auxBusOf(te::AuxReturnPlugin& ret) { return ret.busNumber.get(); }

// Lowest aux bus number that no FX return or hidden sidechain bus owns yet.
int nextFreeAuxBus(te::Edit& edit)
{
    juce::SortedSet<int> used;
    for (auto* track : te::getAudioTracks(edit))
        for (auto* plugin : track->pluginList)
            if (auto* ret = dynamic_cast<te::AuxReturnPlugin*>(plugin))
                used.add(auxBusOf(*ret));
    int bus = 0;
    while (used.contains(bus)) ++bus;
    return bus;
}

// True when routing source into destination would close a feedback loop.
// D93: buses take sends too, so the walk follows outputs and aux sends together.
bool routingWouldCycle(te::AudioTrack& source, te::AudioTrack& destination)
{
    const auto tracks = te::getAudioTracks(source.edit);
    juce::Array<te::AudioTrack*> pending { &destination }, seen;
    while (!pending.isEmpty())
    {
        auto* track = pending.removeAndReturn(pending.size() - 1);
        if (track == &source) return true;
        if (seen.contains(track)) continue;
        seen.add(track);
        if (auto* next = track->getOutput().getDestinationTrack()) pending.add(next);
        for (auto* plugin : track->pluginList)
            if (auto* send = dynamic_cast<te::AuxSendPlugin*>(plugin))
                for (auto* other : tracks)
                    if (auto* ret = findAuxReturn(*other); ret != nullptr && auxBusOf(*ret) == send->getBusNumber())
                        pending.add(other);
    }
    return false;
}

ProjectSession::ProjectSession(const juce::File& settingsDirectory)
    : engine(std::make_unique<te::Engine>(std::make_unique<EditorStorage>(settingsDirectory), std::make_unique<EditorUI>(),
                                         std::make_unique<EditorBehaviour>()))
{
    // D88: in place before any Edit exists. A marker left by the last launch has just quarantined the
    // plugin it names, so the session that was loading may be reopened (D97).
    quarantine = std::make_shared<PluginQuarantine>(engine->getPropertyStorage().getPropertiesFile(),
        engine->getPropertyStorage().getAppCacheFolder().getChildFile("PluginLoadGuard"));
    static_cast<EditorBehaviour&>(engine->getEngineBehaviour()).quarantine = quarantine.get();
    static_cast<EditorBehaviour&>(engine->getEngineBehaviour()).recordingFile
        = [this](te::Track& track, const juce::String& extension) { return newRecordingFile(track, extension); };
    quarantine->onFailure = [this](const PluginQuarantine::Entry& entry)
    { if (onPluginQuarantined) onPluginQuarantined(entry.name + " is quarantined: " + entry.reason.toLowerCase() + ". Its slots keep their settings."); };
    if (quarantine->adoptedAtLaunch() && !interruptedStartupDocument().isAChildOf(recoveryDirectory())) markStartupLoad({});
    morphFollower.startTimerHz(20);
    gainStageFollower.startTimerHz(20);
    // The click level is an application setting kept by the engine's property storage, so a new
    // session starts where the composer left it.
    metronomeGain = juce::jlimit(0.2f, 1.0f, static_cast<float>(static_cast<double>(
        engine->getPropertyStorage().getProperty(te::SettingID::lastClickTrackLevel,
            juce::Decibels::decibelsToGain(metronomeDefaultDb)))));
    // D31: chase is on until the composer turns it off; the preference belongs to the application.
    midiChaseEnabledState = engine->getPropertyStorage().getPropertiesFile()
        .getBoolValue("chaseMidiStateOnLocate", true);
    // D70: the anti-click edge fades, an application preference read when the playback graph is built.
    audioFades::antiClick = engine->getPropertyStorage().getPropertiesFile().getBoolValue(audioFades::settingKey, false);
    // D67: the automatic monitoring mode is an application preference, default On arm or selection.
    autoMonitoringState = static_cast<AutoMonitoring>(juce::jlimit(0, 3, engine->getPropertyStorage().getPropertiesFile()
        .getIntValue("autoMidiMonitoring", static_cast<int>(AutoMonitoring::onArmOrSelection))));
    loadLatencySettings();
    {
        auto* surface = new TapSurface(engine->getExternalControllerManager(), *this);
        tapSurface = surface;
        tapController = engine->getExternalControllerManager().addController(surface);
        setTapTrigger(tap::Trigger::fromString(engine->getPropertyStorage().getPropertiesFile()
            .getValue("tapTempoMidiTrigger")));
    }
    const auto result = newComposition();
    if (result.failed())
        throw std::runtime_error(result.getErrorMessage().toStdString());
    // F03: the windows Tracktion creates for plugin editors hand unconsumed keys to the project.
    if (auto* ui = dynamic_cast<EditorUI*>(&engine->getUIBehaviour()))
    {
        *ui->key = [this](const juce::KeyPress& key) { return onPluginWindowKey && onPluginWindowKey(key); };
        ui->header = [this](const juce::ValueTree& plugin) -> std::unique_ptr<juce::Component>
        { return pluginWindowHeader && canSidechain(plugin) ? pluginWindowHeader(plugin) : nullptr; };
        ui->shown = [this](te::Plugin& plugin) { pluginsShownSinceSave.addIfNotAlreadyThere(plugin.itemID); };
        ui->embed = [this](te::Plugin& plugin) { return embeddedPluginEditor ? embeddedPluginEditor(plugin) : nullptr; };
    }
    engine->getDeviceManager().addChangeListener(this);
    engine->getDeviceManager().deviceManager.addChangeListener(this);
    engine->getPluginManager().knownPluginList.addChangeListener(this); // D87: a scan can bring an ARA plugin back
    monitor = std::make_unique<MonitorFx>(*engine, [this] { return masterOutputPair(); });
    monitor->forwardKey = [this](const juce::KeyPress& key) { return onPluginWindowKey && onPluginWindowKey(key); };
}

ProjectSession::~ProjectSession()
{
    // An async open's Edit not yet adopted goes while the engine exists; the owner released the loader
    // handle (joining its thread) before destroying the session.
    if (pendingOpen) { const std::scoped_lock hold(pendingOpen->lock); pendingOpen->edit.reset(); }
    cancelAudioImport(); // D05: the job's thread stops and removes what it wrote
    quantiseJobs.reset(); // D73: render and detection threads stop
    monitor.reset();
    engine->getPluginManager().knownPluginList.removeChangeListener(this);
    engine->getDeviceManager().removeChangeListener(this);
    engine->getDeviceManager().deviceManager.removeChangeListener(this);
    resetMeterClient();
    endTrackStateGesture(); cancelInstrumentLoad(); detachLiveInputFeedback(); stop();
    tapInhibitor.reset(); // declared before `edit`, so it would outlive it
    midiPreviewState.reset(); // D102: its undo hold must not outlive the edit
    stopStepListening(); // D103: no device may keep calling a listener that is about to go
    tapLearn.reset();
    releaseMacroListeners();
    automationTouch.reset();
    if (tapController) engine->getExternalControllerManager().deleteController(tapController);
    lowLatencyAuto = false; lowLatencyManual = false; updateLowLatency();
    // The edit is destroyed after the members declared below it, and resolves its clips' files while it goes:
    // from here it resolves against the root as it is now, and reads no member that is already gone.
    if (edit) edit->filePathResolver = [root = mediaRoot()](const juce::String& stored) { return projectPackage::resolve(root, stored); };
    forgetUntitledMedia();
}
void ProjectSession::changeListenerCallback(juce::ChangeBroadcaster* source)
{
    if (source == &engine->getPluginManager().knownPluginList) { reconcileAra(); return; }
    // D106: a device, rate or input change stops an audio take first, keeping what it recorded.
    if (!recordingAudioTracks.empty() && isRecording() && deviceFingerprint() != audioTakeDevice) stop();
    audioInputCacheDirty = true;
    const auto result = updateLowLatency();
    if (result.failed()) lowLatencyError = result.getErrorMessage();
}

juce::Result ProjectSession::initialisePlayback()
{
    auto& devices = engine->getDeviceManager();
    if (!playbackInitialised)
    {
        // D65: every MIDI input keeps the last minute for Capture MIDI.
        engine->getPropertyStorage().setProperty(te::SettingID::retrospectiveRecord, capture::windowSeconds);
        devices.initialise(0, 2);
        devices.setMidiDeviceScanIntervalSeconds(1);
        playbackInitialised = true;
    }
    // Device start/reconfiguration defers Tracktion's clock and graph setup.
    // Finish it on the message thread before a caller allocates/starts a context.
    devices.deviceManager.dispatchPendingMessages();
    devices.dispatchPendingUpdates();
    auto* device = devices.deviceManager.getCurrentAudioDevice();
    if (!device || !device->isOpen() || device->getActiveOutputChannels().isZero())
        return juce::Result::fail("No audio output available. Open Audio settings and choose an available device.");
    return updateLowLatency();
}
std::unique_ptr<juce::AudioDeviceSelectorComponent> ProjectSession::createAudioSettings()
{
    stop();
    // Keep settings available when initialisation fails so the user can recover.
    initialisePlayback();
    return std::make_unique<juce::AudioDeviceSelectorComponent>(engine->getDeviceManager().deviceManager,
        0, 512, 0, 512, false, false, false, false);
}
juce::String ProjectSession::midiOutputOwner(const juce::String& deviceID, const juce::ValueTree& exceptTrack) const
{
    if (deviceID.isEmpty()) return {};
    for (auto* track : channelTracks(*edit))
        if (track->state != exceptTrack && midiRoute(*track) == deviceID) return track->getName();
    return {};
}

std::unique_ptr<juce::PluginListComponent> ProjectSession::createPluginSettings()
{
    stop();
    auto& manager = engine->getPluginManager();
    return std::make_unique<juce::PluginListComponent>(manager.pluginFormatManager, manager.knownPluginList,
        engine->getPropertyStorage().getAppCacheFolder().getChildFile("PluginScanDeadMansPedal"),
        &engine->getPropertyStorage().getPropertiesFile(), true);
}
juce::Array<juce::PluginDescription> ProjectSession::instruments() const
{
    juce::Array<juce::PluginDescription> result;
    for (const auto& description : engine->getPluginManager().knownPluginList.getTypes())
        if (description.isInstrument && (description.pluginFormatName == "VST3" || description.pluginFormatName == "AudioUnit"))
            result.add(description);
    return result;
}
juce::String ProjectSession::instrumentName(const juce::ValueTree& target) const
{
    auto* track = resolveTrack(target);
    if (auto* p = instrument(track)) return p->getName() + (p->isMissing() ? " (missing)" : "");
    if (auto* rack = track != nullptr ? instrumentRackOf(*track) : nullptr) return rack->type->rackName.get();
    return "None";
}
juce::String ProjectSession::pluginWarnings() const
{
    juce::StringArray missing;
    for (auto* track : channelTracks(*edit))
        for (auto* p : track->pluginList)
            if (p->isMissing()) missing.add(track->getName() + ": " + p->getName());
    juce::StringArray warnings;
    if (!missing.isEmpty()) warnings.add("Missing plugins: " + missing.joinIntoString(", ")
        + ". State retained. Install the plugin and reopen, or replace it using FX 1.");
    for (auto* track : channelTracks(*edit))
        if (const auto route = midiRoute(*track); route.isNotEmpty())
            warnings.add(track->getName() + ": legacy MIDI route retained (" + route
                + "). To migrate, choose VirtualExternal in FX 1 (replaces this route), then configure MIDI and audio return in its editor.");
    for (auto* track : channelTracks(*edit))
        if (trackOutputUnresolved(track->state))
            warnings.add(track->getName() + ": saved bus destination is missing. Routing stays unresolved until you choose an output.");
    return warnings.joinIntoString("\n");
}
void ProjectSession::synchronisePluginState()
{
    for (auto* p : te::getAllPlugins(*edit, false))
    {
        const auto before = p->state.createCopy();
        p->flushPluginStateToValueTree();
        // Some plugins (Kontakt) write different bytes on every flush, and report parameter changes after
        // loading, with nothing changed. A state difference therefore counts only for a plugin whose editor
        // was open since the last save or open: the editor is where the composer changes a plugin itself.
        const bool couldBeEdited = pluginsShownSinceSave.contains(p->itemID)
                                || (p->windowState != nullptr && p->windowState->isWindowShowing());
        if (couldBeEdited && !before.isEquivalentTo(p->state)) modified = true;
    }
    edit->getUndoManager().dispatchPendingMessages();
}
bool ProjectSession::isModified() const
{
    // F03: the session's own flag is the authority. Tracktion's own changed flag is raised by work
    // the app performs on its own outside the model — the running window's transport, MIDI and
    // device upkeep — so it reported a project as dirty within a second of saving it and asked the
    // composer to save again on quit. A genuine plugin-state change is still caught where it
    // matters, by synchronisePluginState() at every discard decision.
    return modified;
}
void ProjectSession::setPlayStartMode(PlayStartMode mode)
{
    // Document view state: no undo step and no dirty flag, like the editor panel.
    playStartModeState = mode;
}
void ProjectSession::setDocumentViewState(bool editorOpen, int editorHeight)
{
    documentEditorOpenState = editorOpen;
    documentEditorHeightState = editorHeight;
}
void ProjectSession::setTempoTrackHeight(int height)
{
    tempoTrackHeightState = std::clamp(height, 40, 240);
}
void ProjectSession::setViewZoom(ViewZoom zoom)
{
    zoom.arrangementPixelsPerBeat = std::clamp(zoom.arrangementPixelsPerBeat, ViewZoom::minArrangement, ViewZoom::maxArrangement);
    zoom.rollPixelsPerQuarter = std::clamp(zoom.rollPixelsPerQuarter, ViewZoom::minRoll, ViewZoom::maxRoll);
    zoom.rollRowHeight = std::clamp(zoom.rollRowHeight, ViewZoom::minRow, ViewZoom::maxRow);
    viewZoomState = zoom;
}
void ProjectSession::setWaveformZoom(double factor)
{
    waveformZoomState = std::isfinite(factor) ? std::clamp(factor, minWaveformZoom, maxWaveformZoom) : minWaveformZoom;
}
double ProjectSession::waveformZoomStep(bool in) const
{
    // A small tolerance, so a fader value just off a step does not stop there twice.
    constexpr double tolerance = 1.0e-6;
    if (in)
    {
        for (const auto step : waveformZoomSteps) if (step > waveformZoomState + tolerance) return step;
        return maxWaveformZoom;
    }
    for (auto it = waveformZoomSteps.rbegin(); it != waveformZoomSteps.rend(); ++it) if (*it < waveformZoomState - tolerance) return *it;
    return minWaveformZoom;
}
namespace
{
    // "active scale view visible id:height ...": EditItemIDs never contain spaces or colons.
    juce::String fitText(const ProjectSession::ArrangementFit& fit)
    {
        juce::StringArray tokens { fit.active ? "1" : "0", juce::var(fit.scale).toString() /* round-trips exactly */, juce::String(static_cast<juce::int64>(std::llround(fit.view))), juce::String(fit.visible) };
        for (const auto& [id, height] : fit.heights) tokens.add(id + ":" + juce::String(height));
        return tokens.joinIntoString(" ");
    }
    ProjectSession::ArrangementFit fitFromText(const juce::String& text)
    {
        const auto tokens = juce::StringArray::fromTokens(text, " ", {});
        if (tokens.size() < 4) return {};
        ProjectSession::ArrangementFit fit { tokens[1].getDoubleValue(), tokens[2].getDoubleValue(), tokens[3].getIntValue(), {}, tokens[0] == "1" };
        for (int i = 4; i < tokens.size(); ++i)
            if (tokens[i].containsChar(':'))
                fit.heights.emplace_back(tokens[i].upToFirstOccurrenceOf(":", false, false),
                                         tokens[i].fromFirstOccurrenceOf(":", false, false).getIntValue());
        return fit;
    }
    const char* const fitProperties[] { "composerFitBeforeWidth", "composerFitAfterWidth", "composerFitBeforeHeight", "composerFitAfterHeight" };
}
void ProjectSession::resetDocumentViewState()
{
    viewZoomState = {};
    arrangementFitsState = {};
    documentEditorOpenState = false;
    documentEditorHeightState = 480;
    documentRacksHeightState = 0;
    tempoTrackHeightState = 64;
    tempoTrackCollapsedState = false;
    mixerShownState = false;
    racksShownState = false;
    mixerSectionsState = mixerSectionsDefault;
    mixerCollapsedState.clear();
    markerLaneViews.clear();
    chordLaneView = {};
    transposeLaneView = {};
    chordRollState = {};
    chordWrite = {};
    chordPlayViaID = {};
    punchOn = false;
    playStartModeState = PlayStartMode::resume;
    gridState = {};
    rulerRowsState = timecode::bit(timecode::Format::bars);
    transportFormats = { timecode::Format::bars, timecode::Format::time };
    playAnchor.reset();
    partSelection.clear();
}
void ProjectSession::restoreDocumentViewState()
{
    documentEditorOpenState = static_cast<bool>(edit->state["composerEditorOpen"]);
    const auto height = static_cast<int>(edit->state["composerEditorHeight"]);
    documentEditorHeightState = height > 0 ? height : 480;
    setDocumentRacksHeight(edit->state["composerRacksHeight"]);
    // D42: a document without the attributes opens with the default, expanded tempo row.
    setTempoTrackHeight(edit->state.getProperty("composerTempoTrackHeight", 64));
    tempoTrackCollapsedState = static_cast<bool>(edit->state["composerTempoTrackCollapsed"]);
    // D56: a document without the attributes opens on the piano roll with the default sections.
    mixerShownState = static_cast<bool>(edit->state["composerMixerShown"]);
    racksShownState = !mixerShownState && static_cast<bool>(edit->state["composerRacksShown"]);
    setMixerSections(edit->state.getProperty("composerMixerSections", mixerSectionsDefault));
    mixerCollapsedState.clear();
    for (const auto& id : juce::StringArray::fromTokens(edit->state["composerMixerCollapsed"].toString(), " ", {}))
        mixerCollapsedState.insert(id);
    // D48: a document without the attributes opens at the default zoom.
    const ViewZoom defaults;
    setViewZoom({ edit->state.getProperty("composerArrangementZoom", defaults.arrangementPixelsPerBeat),
                  edit->state.getProperty("composerRollZoom", defaults.rollPixelsPerQuarter),
                  edit->state.getProperty("composerRollRowHeight", defaults.rollRowHeight) });
    // D05 refinement: a document without the attribute opens at ×1.
    setWaveformZoom(edit->state.getProperty("composerWaveformZoom", 1.0));
    showGainLinesState = edit->state.getProperty("composerShowGainLines", false);
    showEditorGainLinesState = edit->state.getProperty("composerShowEditorGainLines", false);
    auto& fits = arrangementFitsState;
    ArrangementFit* fitSlots[] { &fits.beforeWidth, &fits.afterWidth, &fits.beforeHeight, &fits.afterHeight };
    for (int i = 0; i < 4; ++i) *fitSlots[i] = fitFromText(edit->state[fitProperties[i]].toString());
    // D06: the chord lane's view state; a document without it opens at the defaults.
    chordLaneView = {};
    setChordLaneHeight(edit->state.getProperty("composerChordLaneHeight", chord::defaultHeight));
    chordLaneView.collapsed = edit->state["composerChordLaneCollapsed"];
    chordLaneView.armed = edit->state["composerChordLaneArmed"];
    chordLaneView.shown = edit->state["composerChordLaneShown"];
    // D78: the transposition lane's view state, likewise.
    transposeLaneView = {};
    setTransposeLaneHeight(edit->state.getProperty("composerTransposeLaneHeight", transpose::defaultHeight));
    transposeLaneView.collapsed = edit->state["composerTransposeLaneCollapsed"];
    transposeLaneView.shown = edit->state["composerTransposeLaneShown"];
    // D06.3: the piano roll's harmony view; missing attributes are the defaults (no fold, both marks on).
    chordRollState = {};
    chordRollState.fold = static_cast<chord::Fold>(std::clamp(static_cast<int>(edit->state["composerRollFold"]), 0, 2));
    chordRollState.scaleRows = edit->state.getProperty("composerRollScaleRows", true);
    chordRollState.transposeRow = edit->state.getProperty("composerRollTransposeRow", true);
    readChordWriteState();
    // D45: each marker lane keeps its height and collapsed state on its own list entry.
    markerLaneViews.clear();
    for (auto lane : edit->state.getChildWithName(markerLaneList))
        if (lane.hasType(markerLaneItem) && lane.hasProperty(markerLaneHeightId))
        {
            setMarkerLaneHeight(lane[markerLaneId].toString(), lane[markerLaneHeightId]);
            setMarkerLaneCollapsed(lane[markerLaneId].toString(), lane[markerLaneCollapsedId]);
        }
    playStartModeState = edit->state["composerPlayStartMode"].toString() == "previousStart"
        ? PlayStartMode::previousStart : PlayStartMode::resume;
    // D39: a document without the attributes opens on Fixed 1/16 straight.
    const auto gridModes = juce::StringArray { "free", "auto", "fixed" }, gridFeels = juce::StringArray { "straight", "triplet", "dotted" };
    gridState = {};
    if (const auto mode = gridModes.indexOf(edit->state["composerGridMode"].toString()); mode >= 0)
        gridState.mode = static_cast<grid::Mode>(mode);
    if (const auto feel = gridFeels.indexOf(edit->state["composerGridFeel"].toString()); feel >= 0)
        gridState.feel = static_cast<grid::Feel>(feel);
    if (edit->state.hasProperty("composerGridValue") && grid::isValue(static_cast<int>(edit->state["composerGridValue"])))
        gridState.value = static_cast<int>(edit->state["composerGridValue"]);
    // D44: a document without the attributes opens with the Bars row and Bars/Time readouts.
    const auto rows = static_cast<int>(edit->state["composerRulerRows"]) & timecode::allRows;
    rulerRowsState = rows != 0 ? rows : timecode::bit(timecode::Format::bars);
    transportFormats = { timecode::Format::bars, timecode::Format::time };
    for (int field = 0; field < 2; ++field)
        if (const auto index = static_cast<int>(edit->state.getProperty("composerTransportFormat" + juce::String(field), -1));
            index >= 0 && index < static_cast<int>(timecode::formats.size()))
            transportFormats[static_cast<size_t>(field)] = timecode::formats[static_cast<size_t>(index)];
    playAnchor.reset();
    // The composer's selection reopens with the document, so the MIDI editor shows the same music.
    // D46: the whole part selection, when there was more than one part.
    partSelection.clear();
    for (const auto& id : juce::StringArray::fromTokens(edit->state["composerSelectedParts"].toString(), " ", {}))
        for (auto* track : channelTracks(*edit))
            for (auto* item : track->getClips())
                if (te::EditItemID::fromID(item->state) == te::EditItemID::fromString(id))
                    partSelection.push_back(item->state);
    const auto savedPart = te::EditItemID::fromString(edit->state["composerSelectedPart"].toString());
    if (savedPart.isValid())
        for (auto* track : channelTracks(*edit))
            for (auto* item : track->getClips())
                if (te::EditItemID::fromID(item->state) == savedPart)
                    if (auto* midi = dynamic_cast<te::MidiClip*>(item))
                    {
                        clip = midi;
                        setActiveTrack(track->state);
                        return;
                    }
    const auto savedTrack = te::EditItemID::fromString(edit->state["composerSelectedTrack"].toString());
    if (savedTrack.isValid())
        for (auto* track : channelTracks(*edit))
            if (te::EditItemID::fromID(track->state) == savedTrack)
            {
                setActiveTrack(track->state);
                return;
            }
}
void ProjectSession::cancelInstrumentLoad()
{
    stopTimer();
    pendingInstrument = nullptr;
    pendingTrack = {};
    loadStatus.clear();
    instrumentQueue.clear();
}
juce::Result ProjectSession::loadInstrument(const juce::PluginDescription& description,
                                           const std::vector<juce::ValueTree>& tracks)
{
    if (pendingInstrument) return juce::Result::fail("An instrument is still loading.");
    instrumentQueue.clear();
    for (const auto& identity : tracks)
        if (auto* track = resolveTrack(identity); track != nullptr && trackKind::isMidi(track->state) && !trackFrozen(identity) && !trackDisabled(identity)) // D81, D83
            instrumentQueue.push_back(identity);
    if (instrumentQueue.empty()) return juce::Result::fail("Choose MIDI tracks for the instrument.");
    queuedInstrument = description;
    const auto first = instrumentQueue.front();
    instrumentQueue.erase(instrumentQueue.begin());
    // The loader targets the active track; swapping only that keeps the composer's selection intact.
    const auto previous = std::exchange(activeTrack, first);
    const auto result = loadInstrument(description);
    activeTrack = previous;
    if (result.failed()) instrumentQueue.clear();
    return result;
}
juce::Result ProjectSession::loadInstrument(const juce::PluginDescription& description)
{
    if (!selectedTrack()) return juce::Result::fail("Create a track before loading an instrument.");
    if (!trackKind::isMidi(selectedTrack()->state))
        return juce::Result::fail(trackKind::isAudio(selectedTrack()->state) ? trackKind::instrumentRefusal
                                                                            : "Routing channels and the master host audio effects, not instruments.");
    if (!description.isInstrument || (description.pluginFormatName != "VST3" && description.pluginFormatName != "AudioUnit"))
        return juce::Result::fail("Choose a VST3 or Audio Unit instrument.");
    if (trackDisabled(selectedTrack()->state)) return juce::Result::fail(trackDisable::message); // D83
    if (pendingInstrument) return juce::Result::fail("An instrument is still loading.");
    // Loading keeps the transport running: Tracktion rebuilds the graph and D31 chases held notes.
    engine->getPluginManager().knownPluginList.addType(description);
    pendingInstrument = edit->getPluginCache().createNewPlugin(te::ExternalPlugin::xmlTypeName, description);
    if (!pendingInstrument) return juce::Result::fail("Instrument creation failed; the previous instrument is retained.");
    pendingInstrument->state.setProperty("composerInstrument", true, nullptr);
    pendingTrack = selectedTrack()->state;
    pendingInstrument->initialiseFully();
    loadStarted = juce::Time::getMillisecondCounterHiRes();
    loadStatus = "Loading " + description.name + "...";
    timerCallback();
    if (pendingInstrument) startTimer(50);
    return loadStatus.startsWith("Failed") ? juce::Result::fail(loadStatus) : juce::Result::ok();
}
void ProjectSession::timerCallback()
{
    auto* plugin = dynamic_cast<te::ExternalPlugin*>(pendingInstrument.get());
    if (!plugin) return;
    if (!plugin->getAudioPluginInstance() && plugin->isInitialisingAsync()
        && juce::Time::getMillisecondCounterHiRes() - loadStarted < 30000) return;
    stopTimer();
    if (!plugin->getAudioPluginInstance())
    {
        loadStatus = "Failed to load instrument: " + plugin->getLoadError() + ". Previous instrument retained.";
        pendingInstrument = nullptr;
        pendingTrack = {};
        instrumentQueue.clear();
        return;
    }
    for (auto* track : channelTracks(*edit))
        if (track->state == pendingTrack)
        {
            // D59.3a: a slot holding an instrument rack takes the new instrument inside the rack.
            if (auto* rack = instrumentRackOf(*track))
            {
                edit->getUndoManager().beginNewTransaction("Add instrument to rack");
                pendingInstrument->state.removeProperty("composerInstrument", nullptr);
                if (!addToInstrumentRack(*rack->type, *pendingInstrument))
                {
                    loadStatus = "Failed to add " + plugin->getName() + " to the rack.";
                    break;
                }
                modified = true;
                loadStatus = "Added " + plugin->getName() + " to " + rack->type->rackName.get();
                if (instrumentQueue.empty()) showOnLoad(*plugin);
                break;
            }
            edit->getUndoManager().beginNewTransaction("Replace instrument");
            if (auto* old = instrument(track)) { old->windowState->closeWindowExplicitly(); old->deleteFromParent(); pruneSidechains(); }
            track->pluginList.insertPlugin(pendingInstrument, 0, nullptr);
            // Instruments are the first FX slot, independent of an existing audio destination.
            if (midiRoute(*track).isNotEmpty()) routeToMainOutput(*track);
            modified = true;
            loadStatus = "Loaded " + plugin->getName();
            // A multi-track load opens only the last instrument's window.
            if (instrumentQueue.empty()) showOnLoad(*plugin);
            break;
        }
    pendingInstrument = nullptr;
    pendingTrack = {};
    // D93: a multi-track load continues with the next track once this one has finished.
    while (!instrumentQueue.empty())
    {
        const auto next = instrumentQueue.front();
        instrumentQueue.erase(instrumentQueue.begin());
        if (resolveTrack(next) == nullptr) continue;
        const auto previous = std::exchange(activeTrack, next);
        const auto result = loadInstrument(queuedInstrument);
        activeTrack = previous;
        if (result.wasOk()) break;
    }
}
juce::Result ProjectSession::removeInstrument()
{
    if (trackFrozen(selectedTrackIdentity())) return juce::Result::fail(frozenMessage); // D81
    cancelInstrumentLoad();
    if (auto* rack = selectedTrack() != nullptr ? instrumentRackOf(*selectedTrack()) : nullptr)
    {
        // The rack's definition goes with its one instance; undo restores both.
        stop();
        edit->getUndoManager().beginNewTransaction("Remove instrument rack");
        removeRack(*edit, *rack);
        pruneSidechains();
        modified = true;
        return juce::Result::ok();
    }
    if (auto* p = instrument(selectedTrack()))
    {
        stop();
        edit->getUndoManager().beginNewTransaction("Remove instrument");
        p->windowState->closeWindowExplicitly();
        p->deleteFromParent();
        pruneSidechains();
        stop();
        modified = true;
    }
    return juce::Result::ok();
}
juce::Result ProjectSession::showInstrumentEditor()
{
    if (selectedTrack() != nullptr && instrumentRackOf(*selectedTrack()) != nullptr)
        return juce::Result::fail("An instrument rack is edited in the FX Racks tab.");
    if (selectedTrack() != nullptr && trackDisabled(selectedTrack()->state)) return juce::Result::fail(trackDisable::message); // D83
    auto* p = instrument(selectedTrack());
    if (p && p->isDisabled()) return juce::Result::fail(quarantineMessage(p->getName(), quarantine->reason(p->getIdentifierString())));
    if (!p || !p->getAudioPluginInstance()) return juce::Result::fail("Instrument unavailable. Scan plugins and load or replace the instrument.");
    p->showWindowExplicitly();
    return juce::Result::ok();
}
void ProjectSession::applyMetronome()
{
    if (edit == nullptr) return;
    const bool wasClean = !isModified();
    metronomeEnabledState = false;
    edit->clickTrackEnabled = false;
    edit->clickTrackEmphasiseBars = true;
    edit->setClickTrackVolume(metronomeGain);
    if (wasClean) edit->resetChangedStatus();
}
ProjectSession::CountIn ProjectSession::countIn() const
{
    const int stored = engine->getPropertyStorage().getProperty(te::SettingID::countInMode);
    return stored == static_cast<int>(te::Edit::CountIn::oneBar) ? CountIn::oneBar
         : stored == static_cast<int>(te::Edit::CountIn::twoBar) ? CountIn::twoBars : CountIn::off;
}
juce::Result ProjectSession::setCountIn(CountIn bars)
{
    if (isPlaying() || isRecording()) return juce::Result::fail("Stop the transport before changing the count-in.");
    // Tracktion's own setting: its Record counts in from it, and Play reads the same bars.
    engine->getPropertyStorage().setProperty(te::SettingID::countInMode, static_cast<int>(
        bars == CountIn::oneBar ? te::Edit::CountIn::oneBar : bars == CountIn::twoBars ? te::Edit::CountIn::twoBar : te::Edit::CountIn::none));
    return juce::Result::ok();
}
bool ProjectSession::openPluginOnLoad() const
{
    return engine->getPropertyStorage().getPropertiesFile().getBoolValue("openPluginOnLoad", true);
}
juce::Result ProjectSession::setOpenPluginOnLoad(bool open)
{
    auto& properties = engine->getPropertyStorage().getPropertiesFile();
    properties.setValue("openPluginOnLoad", open);
    return properties.saveIfNeeded() ? juce::Result::ok() : juce::Result::fail("The plugin setting could not be saved.");
}
bool ProjectSession::followPlayhead() const
{
    return engine->getPropertyStorage().getPropertiesFile().getBoolValue("followPlayhead", true);
}
juce::Result ProjectSession::setFollowPlayhead(bool follow)
{
    auto& properties = engine->getPropertyStorage().getPropertiesFile();
    properties.setValue("followPlayhead", follow);
    return properties.saveIfNeeded() ? juce::Result::ok() : juce::Result::fail("The playhead setting could not be saved.");
}
void ProjectSession::showOnLoad(te::Plugin& plugin)
{
    if (!openPluginOnLoad()) return;
    if (auto* external = dynamic_cast<te::ExternalPlugin*>(&plugin); external && external->getAudioPluginInstance())
        external->showWindowExplicitly();
}
bool ProjectSession::countInOnPlay() const
{
    return engine->getPropertyStorage().getPropertiesFile().getBoolValue("countInOnPlay", false);
}
juce::Result ProjectSession::setCountInOnPlay(bool onPlay)
{
    auto& properties = engine->getPropertyStorage().getPropertiesFile();
    properties.setValue("countInOnPlay", onPlay);
    return properties.saveIfNeeded() ? juce::Result::ok() : juce::Result::fail("The count-in setting could not be saved.");
}
juce::Result ProjectSession::setMetronomeEnabled(bool enabled)
{
    if (edit == nullptr) return juce::Result::fail("No composition is open.");
    const bool wasClean = !isModified();
    metronomeEnabledState = enabled;
    edit->clickTrackEnabled = enabled;
    // A downbeat accent is what makes a click useful to a composer; it is not a user setting.
    edit->clickTrackEmphasiseBars = true;
    if (wasClean) edit->resetChangedStatus();
    return juce::Result::ok();
}
double ProjectSession::metronomeVolumeDb() const
{
    return juce::Decibels::gainToDecibels(static_cast<double>(metronomeGain));
}
juce::Result ProjectSession::setMetronomeVolumeDb(double db)
{
    if (edit == nullptr) return juce::Result::fail("No composition is open.");
    if (!std::isfinite(db)) return juce::Result::fail("Metronome level must be a finite number.");
    const bool wasClean = !isModified();
    // Tracktion clamps the click gain to 0.2..1.0; mirror it so the stored setting tells the truth.
    const auto gain = static_cast<float>(juce::Decibels::decibelsToGain(juce::jlimit(metronomeMinimumDb, 0.0, db)));
    metronomeGain = juce::jlimit(0.2f, 1.0f, gain);
    edit->setClickTrackVolume(metronomeGain);
    if (wasClean) edit->resetChangedStatus();
    return juce::Result::ok();
}
int ProjectSession::legatoOverlapTicks() const
{
    return std::clamp(engine->getPropertyStorage().getPropertiesFile().getIntValue("legatoOverlapTicks", 0), 0, 960);
}
namespace
{
// D98: one line per entry, "<milliseconds since 1970>\t<absolute path>", newest first.
constexpr auto recentDocumentsKey = "recentDocuments";
std::vector<ProjectSession::RecentDocument> parseRecents(const juce::String& stored)
{
    std::vector<ProjectSession::RecentDocument> recents;
    for (const auto& line : juce::StringArray::fromLines(stored))
    {
        const auto path = line.fromFirstOccurrenceOf("\t", false, false);
        if (!juce::File::isAbsolutePath(path)) continue;
        const juce::File file(path);
        if (std::any_of(recents.begin(), recents.end(), [&](const auto& r) { return r.file == file; })) continue;
        recents.push_back({ file, juce::Time(line.upToFirstOccurrenceOf("\t", false, false).getLargeIntValue()) });
        if (static_cast<int>(recents.size()) == ProjectSession::maximumRecentDocuments) break;
    }
    return recents;
}
juce::Result storeRecents(juce::PropertiesFile& properties, const std::vector<ProjectSession::RecentDocument>& recents)
{
    juce::StringArray lines;
    for (const auto& recent : recents) lines.add(juce::String(recent.opened.toMilliseconds()) + "\t" + recent.file.getFullPathName());
    properties.setValue(recentDocumentsKey, lines.joinIntoString("\n"));
    return properties.saveIfNeeded() ? juce::Result::ok() : juce::Result::fail("The recent sessions could not be saved.");
}
}
void ProjectSession::rememberDocument(const juce::File& file)
{
    auto recents = recentDocuments();
    recents.erase(std::remove_if(recents.begin(), recents.end(), [&](const auto& r) { return r.file == file; }), recents.end());
    recents.insert(recents.begin(), { file, juce::Time::getCurrentTime() });
    if (static_cast<int>(recents.size()) > maximumRecentDocuments) recents.resize((size_t) maximumRecentDocuments);
    storeRecents(engine->getPropertyStorage().getPropertiesFile(), recents);
}
std::vector<ProjectSession::RecentDocument> ProjectSession::recentDocuments() const
{
    auto& properties = engine->getPropertyStorage().getPropertiesFile();
    if (properties.containsKey(recentDocumentsKey)) return parseRecents(properties.getValue(recentDocumentsKey));
    // A computer that only knows D97's last document starts its list with it.
    const auto legacy = properties.getValue("lastDocument");
    if (!juce::File::isAbsolutePath(legacy)) return {};
    const juce::File file(legacy);
    return { { file, file.getLastModificationTime() } };
}
juce::Result ProjectSession::removeRecentDocument(const juce::File& file)
{
    auto recents = recentDocuments();
    const auto before = recents.size();
    recents.erase(std::remove_if(recents.begin(), recents.end(), [&](const auto& r) { return r.file == file; }), recents.end());
    if (recents.size() == before) return juce::Result::fail("That session is not in the recent list.");
    return storeRecents(engine->getPropertyStorage().getPropertiesFile(), recents);
}
juce::Result ProjectSession::clearRecentDocuments()
{
    return storeRecents(engine->getPropertyStorage().getPropertiesFile(), {});
}
juce::File ProjectSession::lastDocument() const
{
    const auto recents = recentDocuments();
    return recents.empty() ? juce::File() : recents.front().file;
}
ProjectSession::StartupMode ProjectSession::startupMode() const
{
    auto& properties = engine->getPropertyStorage().getPropertiesFile();
    const auto stored = properties.getValue("startupMode");
    if (stored == "reopenLast") return StartupMode::reopenLast;
    if (stored == "empty") return StartupMode::empty;
    if (stored == "chooser") return StartupMode::chooser;
    // D97 stored a switch whose default was on: only an explicit off is kept (Start empty); on takes the new default.
    if (properties.containsKey("reopenLastSession") && !properties.getBoolValue("reopenLastSession")) return StartupMode::empty;
    return StartupMode::chooser;
}
juce::Result ProjectSession::setStartupMode(StartupMode mode)
{
    auto& properties = engine->getPropertyStorage().getPropertiesFile();
    properties.setValue("startupMode", mode == StartupMode::reopenLast ? "reopenLast" : mode == StartupMode::empty ? "empty" : "chooser");
    return properties.saveIfNeeded() ? juce::Result::ok() : juce::Result::fail("The startup setting could not be saved.");
}
juce::File ProjectSession::interruptedStartupDocument() const
{
    auto& properties = engine->getPropertyStorage().getPropertiesFile();
    if (const auto path = properties.getValue("startupLoadDocument"); juce::File::isAbsolutePath(path)) return juce::File(path);
    // A D97 mark is a bare flag for the last document.
    return properties.getBoolValue("startupLoadInProgress", false) ? lastDocument() : juce::File();
}
void ProjectSession::markStartupLoad(const juce::File& loading)
{
    auto& properties = engine->getPropertyStorage().getPropertiesFile();
    properties.removeValue("startupLoadInProgress");
    properties.setValue("startupLoadDocument", loading == juce::File() ? juce::String() : loading.getFullPathName());
    properties.saveIfNeeded(); // must reach disk before a load that may crash
}
std::vector<ProjectSession::PluginPlace> ProjectSession::activePlugins(const juce::File& file)
{
    std::vector<PluginPlace> found;
    std::unique_ptr<juce::XmlElement> xml;
    if (documentXml::read(projectPackage::editFile(file), xml).failed()) return found;
    std::function<void(const juce::XmlElement&, const juce::String&)> walk = [&](const juce::XmlElement& element, const juce::String& place)
    {
        auto here = place;
        if (element.hasTagName("TRACK")) here = element.getStringAttribute("name", "Track");
        else if (element.hasTagName("RACK")) here = "Rack " + element.getStringAttribute("name");
        if (element.hasTagName("PLUGIN") && element.getStringAttribute("type") == te::ExternalPlugin::xmlTypeName)
            found.push_back({ element.getStringAttribute("name", "Plugin"), here });
        for (auto* child : element.getChildIterator()) walk(*child, here);
    };
    walk(*xml, "Master");
    return found;
}
juce::Result ProjectSession::setLegatoOverlapTicks(int ticks)
{
    if (ticks < 0 || ticks > 960) return juce::Result::fail("Legato overlap: 0 to 960 ticks.");
    auto& properties = engine->getPropertyStorage().getPropertiesFile();
    properties.setValue("legatoOverlapTicks", ticks);
    properties.saveIfNeeded();
    return juce::Result::ok();
}
juce::Result ProjectSession::setMidiChaseEnabled (bool enabled)
{
    midiChaseEnabledState = enabled;
    auto& properties = engine->getPropertyStorage().getPropertiesFile();
    properties.setValue ("chaseMidiStateOnLocate", enabled);
    properties.saveIfNeeded();
    refreshMidiChase();
    updateLowLatency();
    return juce::Result::ok();
}
void ProjectSession::refreshMidiChase()
{
    auto& registry = chase::Registry::instance();
    if (edit == nullptr) { registry.clear(); refreshChordPlayback(); return; }
    for (auto* track : channelTracks(*edit))
    {
        const auto trackID = track->itemID.getRawID();
        if (! midiChaseEnabledState) { registry.publish (trackID, {}); continue; }
        std::vector<te::MidiClip*> clips;
        for (auto* item : track->getClips())
            if (auto* midi = dynamic_cast<te::MidiClip*> (item)) clips.push_back (midi);
        registry.publish (trackID, clips.empty() ? nullptr : chase::build (clips));
    }
    registry.sweep();
    // D06.2: the same moments (a document, a play start, a locate) republish the chords of Play via.
    refreshChordPlayback();
}

juce::Result ProjectSession::newComposition(bool starterPianoPart)
{
    endTrackStateGesture();
    // te::createEmptyEdit with Tracktion's default track only when the starter part needs it.
    const auto id = te::ProjectItemID::createNewID({});
    te::Edit::Options options { *engine, te::loadEditFromFile(*engine, {}, id), id };
    options.numAudioTracks = starterPianoPart ? 1 : 0;
    auto candidate = te::Edit::createEdit(std::move(options));
    if (!candidate)
        return juce::Result::fail("Could not create the composition.");
    candidate->tempoSequence.getTempo(0)->setBpm(120);
    te::MidiClip::Ptr midi;
    if (starterPianoPart)
    {
        candidate->ensureNumberOfAudioTracks(1);
        auto* track = channelTracks(*candidate)[0];
        track->setName("Piano");
        midi = te::insertMIDIClip(*track, "MIDI part", candidate->tempoSequence.toTime(
            te::BeatRange { te::BeatPosition::fromBeats(0), te::BeatPosition::fromBeats(16) }));
        if (!midi)
            return juce::Result::fail("Could not create the MIDI part.");
    }
    candidate->state.setProperty("composerSchemaVersion", 3, nullptr);
    // Track construction during Undo must not lazily create the scene tree through the undo manager.
    candidate->getSceneList();
    candidate->getUndoManager().clearUndoHistory();
    candidate->resetChangedStatus();
    cancelInstrumentLoad();
    stop();
    resetMeterClient();
    clip = nullptr;
    chase::Registry::instance().clear();
    chordPlayback::Registry::instance().clear();
    transpose::Registry::instance().clear();
    chordAuditioned.clear();
    armMacroMap({}, {}); // D59.2: map mode listens to the old edit's parameters
    automationTouch.reset(); lastTouched = nullptr; // D61: the touch watcher listens to the old edit
    endTrackStateGesture(); tapSequence.reset(); tapInhibitor.reset(); // F06: no undo hold may outlive the old edit
    midiPreviewState.reset(); // D102: the preview's undo hold belongs to the old edit
    cancelAudioImport(); // D05: an import belongs to the old document
    forgetUntitledMedia();
    edit = std::move(candidate);
    documentFile = juce::File();
    installMediaResolver(*edit);
    adoptCrossfades(*edit); // D70: older overlaps keep summing
    adoptEarlierStretch(*edit); // D75: a stretch kept as Tracktion's speed becomes the part's ratio
    resumeWarpRenders(); // D73: a warped copy missing on open is rendered again; D75: a stretched one too
    resetCapture(); // D65: nothing played into another document is offered here
    unavailableArticulationsReported.clear();
    midi::opaqueMidiEncountered = false;
    watchParameterTouches();
    clip = midi;
    // D29: every composition owns exactly one master channel; a brand-new document starts clean.
    ensureMasterTrack();
    neutraliseEngineMaster();
    assignTrackKinds();
    edit->getUndoManager().clearUndoHistory();
    edit->resetChangedStatus();
    masterCreated = false;
    setActiveTrack(clip ? clip->getTrack()->state : juce::ValueTree());
    documentFile = juce::File();
    // Loop state belongs to the document view, never to a new or reopened composition.
    loopEnabled = false;
    edit->getTransport().looping = false;
    applyMetronome();
    edit->resetChangedStatus();
    modified = false;
    retireRecovery();
    pluginsShownSinceSave.clear(); // plugin editors count again from here
    resetDocumentViewState();
    refreshMidiChase();
    updateLowLatency();
    return juce::Result::ok();
}

std::vector<PartInfo> ProjectSession::parts() const
{
    // Asked on every paint, hit test and pointer move: the list is read again only once the edit has changed.
    if (!juce::MessageManager::existsAndIsCurrentThread()) return readParts();
    if (const auto generation = editGeneration(); partsGeneration != generation)
    {
        partsRead = readParts();
        partsGeneration = generation;
        partsPresence.first = ~std::uint64_t {};
    }
    // A file's presence is not in the edit: it is asked again at most twice a second, and at once after the
    // presence cache is cleared (an import, a relink, a finished render).
    if (const auto now = juce::Time::getMillisecondCounterHiRes(); partsPresence.first != mediaPresence.epoch || now - partsPresence.second > 500.0)
    {
        for (auto& part : partsRead)
            if (part.audio) part.missing = mediaMissing(part.identity[te::IDs::source].toString(), now);
        partsPresence = { mediaPresence.epoch, now };
    }
    return partsRead;
}
std::vector<PartInfo> ProjectSession::readParts() const
{
    std::vector<PartInfo> result;
    auto tracks = channelTracks(*edit);
    for (int i = 0; i < tracks.size(); ++i)
        for (auto* item : tracks[i]->getClips())
            if (item->state.hasProperty(audioTakes::segmentOfID)) continue; // D76: a host's comp, not a part
            else if (auto* midi = dynamic_cast<te::MidiClip*>(item))
                result.push_back({ midi->state, midi->getName(), i,
                    edit->tempoSequence.toBeats(midi->getPosition().time.getStart()).inBeats(), clipBeats(*midi) });
            else if (auto* wave = dynamic_cast<te::WaveAudioClip*>(item))
                result.push_back({ wave->state, wave->getName(), i,
                    edit->tempoSequence.toBeats(wave->getPosition().time.getStart()).inBeats(), clipBeats(*wave), true,
                    mediaMissing(wave->state[te::IDs::source].toString()) });
    for (auto& part : result) part.muted = static_cast<bool>(part.identity[te::IDs::mute]); // D106
    return result;
}
juce::StringArray ProjectSession::trackNames() const
{
    juce::StringArray names;
    for (auto* track : channelTracks(*edit)) names.add(track->getName());
    return names;
}
int ProjectSession::musicalTrackCount() const
{
    int count = 0;
    for (auto* track : channelTracks(*edit))
        if (trackRole::read(track->state) != TrackRole::master) ++count;
    return count;
}
bool ProjectSession::trackHasParts(const juce::ValueTree& identity) const
{
    if (auto* track = channelOf(identity)) return !track->getClips().isEmpty();
    return false;
}
juce::String ProjectSession::trackName(const juce::ValueTree& identity) const
{
    if (auto* track = channelOf(identity)) return track->getName();
    return {};
}
juce::ValueTree ProjectSession::selectedTrackIdentity() const { auto* track = selectedTrack(); return track ? track->state : juce::ValueTree(); }
int ProjectSession::selectedTrackIndex() const
{
    return channelTracks(*edit).indexOf(selectedTrack());
}
juce::ValueTree ProjectSession::trackIdentity(int index) const
{
    if (const auto* known = channelIndex())
    {
        if (!juce::isPositiveAndBelow(index, known->tracks.size())) return {};
        if (auto* track = known->tracks[static_cast<size_t>(index)].get()) return track->state;
    }
    const auto tracks = channelTracks(*edit);
    return juce::isPositiveAndBelow(index, tracks.size()) ? tracks[index]->state : juce::ValueTree();
}
void ProjectSession::setActiveTrack(const juce::ValueTree& identity)
{
    const auto before = selectedTrackIdentity();
    const bool folderBefore = selectedFolderID.isNotEmpty();
    selectedFolderID.clear();
    activeTrack = trackAnchor = identity;
    trackSelection.clear();
    if (identity.isValid()) trackSelection.push_back(identity);
    refreshAutoMonitoringAfterSelection(before, folderBefore);
}
void ProjectSession::refreshAutoMonitoringAfterSelection(const juce::ValueTree& before, bool folderBefore)
{
    // D67: selection moves Auto monitoring at once; other selection changes cost nothing.
    if (autoMonitoringState != AutoMonitoring::onSelection && autoMonitoringState != AutoMonitoring::onArmOrSelection) return;
    if (before != selectedTrackIdentity() || folderBefore != selectedFolderID.isNotEmpty()) updateMidiInputs();
}
bool ProjectSession::selectTrack(int index, bool extend)
{
    const auto identity = trackIdentity(index);
    if (!identity.isValid()) return false;
    if (!extend) { setActiveTrack(identity); return true; }
    const auto tracks = channelTracks(*edit);
    int anchor = index;
    for (int i = 0; i < tracks.size(); ++i)
        if (tracks[i]->state == trackAnchor) { anchor = i; break; }
    trackAnchor = tracks[anchor]->state;
    activeTrack = identity;
    trackSelection.clear();
    for (int i = std::min(anchor, index); i <= std::max(anchor, index); ++i)
        trackSelection.push_back(tracks[i]->state);
    return true;
}
te::Clip* ProjectSession::findClip(const juce::ValueTree& identity) const
{
    // The index answers on the message thread; a clip it does not know yet (or no longer) is looked for in full.
    if (const auto* index = channelIndex())
        if (const auto found = index->clips.find(te::EditItemID::fromID(identity).getRawID()); found != index->clips.end())
            if (auto* item = found->second.get(); item != nullptr && item->state == identity) return item;
    for (auto* track : channelTracks(*edit))
        for (auto* item : track->getClips())
            if (item->state == identity) return item;
    return nullptr;
}
te::MidiClip* ProjectSession::findPart(const juce::ValueTree& identity) const
{
    return identity.isValid() ? dynamic_cast<te::MidiClip*>(findClip(identity)) : nullptr;
}
juce::ValueTree ProjectSession::selectedPart() const { return clip ? clip->state : juce::ValueTree(); }
bool ProjectSession::selectPart(const juce::ValueTree& identity)
{
    if (partFrozen(identity)) return false; // D81: a frozen part is not selected or edited
    takeInEditor.reset(); // D66: selecting a part returns the editor to the comp
    if (auto* found = findPart(identity))
    {
        clip = found;
        partSelection = { identity };
        setActiveTrack(found->getTrack()->state);
        return true;
    }
    // D05: an audio part is selected in the arrangement only; the MIDI editor shows no part.
    if (auto* audio = findAudioPart(identity))
    {
        clip = nullptr;
        partSelection = { identity };
        setActiveTrack(audio->getTrack()->state);
        return true;
    }
    return false;
}
std::vector<juce::ValueTree> ProjectSession::selectedParts() const
{
    if (!clip) return {};
    if (std::find(partSelection.begin(), partSelection.end(), clip->state) == partSelection.end())
        return { clip->state };
    std::vector<juce::ValueTree> result;
    for (const auto& part : parts())
        if (!part.audio && std::find(partSelection.begin(), partSelection.end(), part.identity) != partSelection.end())
            result.push_back(part.identity);
    return result;
}
bool ProjectSession::isPartSelected(const juce::ValueTree& identity) const
{
    const auto selection = selectedArrangementParts();
    return identity.isValid() && std::find(selection.begin(), selection.end(), identity) != selection.end();
}
bool ProjectSession::selectParts(const std::vector<juce::ValueTree>& identities, const juce::ValueTree& active)
{
    std::vector<juce::ValueTree> valid;
    for (const auto& identity : identities)
        if (findAnyPart(identity) && !partFrozen(identity) && std::find(valid.begin(), valid.end(), identity) == valid.end())
            valid.push_back(identity);
    if (valid.empty()) return false;
    takeInEditor.reset();
    partSelection = valid;
    const auto chosen = std::find(valid.begin(), valid.end(), active) != valid.end() ? active : valid.front();
    activeAudioPart = chosen;
    // D05: the active part is the MIDI editor's; with audio parts only, the editor shows none.
    juce::ValueTree editorPart = findPart(chosen) ? chosen : juce::ValueTree();
    for (const auto& identity : valid) if (!editorPart.isValid() && findPart(identity)) editorPart = identity;
    clip = editorPart.isValid() ? findPart(editorPart) : nullptr;
    setActiveTrack(findAnyPart(chosen)->getTrack()->state);
    if (clip && partVisibility(editorPart) != PartVisibility::shown) setPartVisibility(editorPart, PartVisibility::shown);
    return true;
}
bool ProjectSession::setActivePart(const juce::ValueTree& identity)
{
    // The whole selection, audio parts included (D73: double-click on one of several audio parts makes it the guide).
    if (!isPartSelected(identity)) return false;
    const auto selection = selectedArrangementParts();
    return selectParts(selection, identity);
}
namespace
{
const juce::Identifier editorVisibilityId ("composerEditorVisibility");
}
ProjectSession::PartVisibility ProjectSession::partVisibility(const juce::ValueTree& identity) const
{
    const auto value = identity[editorVisibilityId].toString();
    return value == "ghost" ? PartVisibility::ghost : value == "hidden" ? PartVisibility::hidden : PartVisibility::shown;
}
juce::Result ProjectSession::setPartVisibility(const juce::ValueTree& identity, PartVisibility visibility)
{
    auto* part = findPart(identity);
    if (!part) return juce::Result::fail("Part no longer exists.");
    if (partVisibility(identity) == visibility) return juce::Result::ok();
    if (visibility != PartVisibility::shown && clip && part == clip.get())
    {
        // The active role moves to the next shown part after this one, wrapping around.
        const auto selection = selectedParts();
        const auto at = std::find(selection.begin(), selection.end(), identity) - selection.begin();
        juce::ValueTree next;
        for (size_t step = 1; step < selection.size() && !next.isValid(); ++step)
        {
            const auto& candidate = selection[(static_cast<size_t>(at) + step) % selection.size()];
            if (partVisibility(candidate) == PartVisibility::shown) next = candidate;
        }
        if (!next.isValid()) return juce::Result::fail("At least one part must stay shown in the MIDI editor.");
        clip = findPart(next);
        setActiveTrack(clip->getTrack()->state);
    }
    auto state = part->state;
    if (visibility == PartVisibility::shown) state.removeProperty(editorVisibilityId, nullptr);
    else state.setProperty(editorVisibilityId, visibility == PartVisibility::ghost ? "ghost" : "hidden", nullptr);
    modified = true;
    return juce::Result::ok();
}
std::vector<te::MidiClip*> ProjectSession::editorParts(bool includeGhosts) const
{
    std::vector<te::MidiClip*> result;
    for (const auto& identity : selectedParts())
    {
        const auto visibility = partVisibility(identity);
        auto* part = findPart(identity);
        if (part == clip.get() || visibility == PartVisibility::shown || (includeGhosts && visibility == PartVisibility::ghost))
            result.push_back(part);
    }
    return result;
}
double ProjectSession::editorOriginInBeats() const
{
    if (!clip) return 0;
    auto origin = selectedPartStartInBeats();
    for (auto* part : editorParts(true)) origin = std::min(origin, partStartInBeats(*part));
    return origin;
}
double ProjectSession::editorLengthInBeats() const
{
    if (!clip) return 0;
    const auto origin = editorOriginInBeats();
    double end = origin;
    for (auto* part : editorParts(true)) end = std::max(end, partStartInBeats(*part) + clipBeats(*part));
    return end - origin;
}
juce::ValueTree ProjectSession::partOfNote(const juce::ValueTree& note) const
{
    // A note lives under its clip's SEQUENCE, or under TAKES/SEQUENCE once the clip has takes.
    for (auto tree = note.getParent(); tree.isValid(); tree = tree.getParent())
        if (tree.hasType(te::IDs::MIDICLIP)) return tree;
    return {};
}
juce::Result ProjectSession::moveParts(const std::vector<juce::ValueTree>& identities, int trackOffset, double beatOffset)
{
    for (const auto& candidate : identities) if (partFrozen(candidate)) return juce::Result::fail(frozenMessage); // D81
    const auto tracks = channelTracks(*edit);
    struct Move { te::Clip* part; te::MidiClip* midi; int track; double start; };
    std::vector<Move> moves;
    for (const auto& identity : identities)
    {
        auto* part = findAnyPart(identity);
        if (!part) return juce::Result::fail("Part no longer exists.");
        auto* midi = dynamic_cast<te::MidiClip*>(part);
        const auto track = tracks.indexOf(dynamic_cast<te::AudioTrack*>(part->getTrack())) + trackOffset;
        const auto start = edit->tempoSequence.toBeats(part->getPosition().getStart()).inBeats() + beatOffset;
        if (track < 0 || track >= tracks.size() || !validPartRange(*edit, start, clipBeats(*part)))
            return juce::Result::fail("Invalid track or part start.");
        if (static_cast<bool>(tracks[track]->state["composerFrozen"])) return juce::Result::fail(frozenMessage); // D81
        if (!trackRole::acceptsClips(trackRole::read(tracks[track]->state)))
            return juce::Result::fail("Routing channels and the master cannot hold MIDI or audio parts.");
        if (midi && trackKind::isAudio(tracks[track]->state)) return juce::Result::fail(trackKind::midiPartRefusal);
        moves.push_back({ part, midi, track, start });
    }
    if (moves.empty() || (trackOffset == 0 && std::abs(beatOffset) < 1.0e-9)) return juce::Result::ok();
    std::vector<directions::Part> articulationMoves;
    for (const auto& move : moves)
    {
        if (!move.midi) continue;
        auto p = directions::describe(*move.midi);
        p.end = move.start + (p.end - p.start); p.start = move.start; p.track = tracks[move.track]->state;
        articulationMoves.push_back(std::move(p));
    }
    if (auto result = directions::preflight(*edit, articulationMoves); result.failed()) return result;
    const bool anyMidi = std::any_of(moves.begin(), moves.end(), [](const Move& m) { return m.midi != nullptr; });
    const bool anyAudio = std::any_of(moves.begin(), moves.end(), [](const Move& m) { return m.midi == nullptr; });
    edit->getUndoManager().beginNewTransaction(anyMidi && anyAudio ? "Move parts" : anyAudio ? "Move audio parts" : "Move MIDI parts");
    for (const auto& move : moves)
    {
        // D05: an audio part keeps its length in seconds; a MIDI part its length in beats.
        const auto startTime = edit->tempoSequence.toTime(te::BeatPosition::fromBeats(move.start));
        const auto range = move.midi ? edit->tempoSequence.toTime(te::BeatRange { te::BeatPosition::fromBeats(move.start),
                                           te::BeatPosition::fromBeats(move.start + clipBeats(*move.part)) })
                                     : te::TimeRange(startTime, move.part->getPosition().getLength());
        if (move.part->getTrack() != tracks[move.track] && !move.part->moveTo(*tracks[move.track]))
            return juce::Result::fail("Could not move the part.");
        move.part->setPosition({ range, move.part->getPosition().offset });
    }
    if (anyAudio) reconcileCrossfades(); // D70
    if (clip) setActiveTrack(clip->getTrack()->state);
    modified = true;
    return juce::Result::ok();
}
void ProjectSession::restoreSelection()
{
    const auto track = activeTrack;
    // D81: frozen parts are neither selected nor shown in the editor.
    partSelection.erase(std::remove_if(partSelection.begin(), partSelection.end(), [this](const auto& id) { return partFrozen(id); }), partSelection.end());
    if (clip && partFrozen(clip->state)) clip = nullptr;
    if (partFrozen(activeAudioPart)) activeAudioPart = {};
    if (!clip || !findPart(clip->state))
    {
        clip = nullptr;
        // D46: the active part left the selection; the next remaining shown part takes its role.
        for (const auto visibility : { PartVisibility::shown, PartVisibility::ghost, PartVisibility::hidden })
            for (const auto& identity : partSelection)
                if (!clip && findPart(identity) && partVisibility(identity) == visibility) clip = findPart(identity);
        if (clip && partVisibility(clip->state) != PartVisibility::shown) clip->state.removeProperty(editorVisibilityId, nullptr);
        // D05: a selection of audio parts only keeps the editor empty; otherwise the first MIDI part.
        const bool audioSelected = std::any_of(partSelection.begin(), partSelection.end(), [this](const auto& id) { return findAudioPart(id) != nullptr; });
        if (!clip && !audioSelected)
            for (const auto& part : parts())
                if (!part.audio && !partFrozen(part.identity)) { clip = findPart(part.identity); break; }
    }
    const auto tracks = channelTracks(*edit);
    for (auto* current : tracks)
        if (current->state == track) { setActiveTrack(track); return; }
    setActiveTrack(clip ? clip->getTrack()->state : (tracks.isEmpty() ? juce::ValueTree() : tracks[0]->state));
}
te::RackInstance* instrumentRackOf(te::AudioTrack& track)
{
    for (auto* plugin : track.pluginList)
        if (auto* rack = dynamic_cast<te::RackInstance*>(plugin); rack != nullptr && static_cast<bool>(rack->state["composerInstrument"]))
            return rack;
    return nullptr;
}
int ProjectSession::trackHeight(const juce::ValueTree& identity) const
{
    const auto value = identity.getProperty(trackHeight::property);
    // XML-backed ValueTrees restore attributes as strings, including our integer property.
    if (value.isString())
    {
        const auto text = value.toString();
        if (text.isEmpty() || text.length() > 3 || !text.containsOnly("0123456789"))
            return trackHeight::normal;
    }
    else if (!(value.isInt() || value.isInt64() || value.isDouble())) return trackHeight::normal;
    const double height = static_cast<double>(value);
    return std::isfinite(height) && height >= trackHeight::minimum && height <= trackHeight::maximum
        && height == std::floor(height) ? static_cast<int>(height) : trackHeight::normal;
}
juce::Result ProjectSession::setTrackHeight(const juce::ValueTree& identity, int height)
{
    return setTrackHeights({ { identity, height } });
}
juce::Result ProjectSession::setTrackHeights(const std::vector<std::pair<juce::ValueTree, int>>& heights)
{
    std::vector<std::pair<te::AudioTrack*, int>> changes;
    for (const auto& [identity, height] : heights)
    {
        if (height < trackHeight::minimum || height > trackHeight::maximum)
            return juce::Result::fail("Track height is outside the supported range.");
        const auto tracks = channelTracks(*edit);
        const auto found = std::find_if(tracks.begin(), tracks.end(), [&](auto* track) { return track->state == identity; });
        if (found == tracks.end()) return juce::Result::fail("Track no longer exists.");
        if (trackHeight(identity) != height) changes.emplace_back(*found, height);
    }
    if (changes.empty()) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Resize track");
    for (const auto& [track, height] : changes) track->state.setProperty(trackHeight::property, height, &history);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}
namespace
{
const juce::Identifier inlineEditingId ("composerInlineEditing"), inlineVelocityId ("composerInlineVelocity"),
    inlineVelocityHeightId ("composerInlineVelocityHeight");
}
int ProjectSession::inlineVelocityHeight(const juce::ValueTree& identity) const
{
    // XML-backed trees restore the attribute as a string; anything unreadable falls back to the default.
    return juce::jlimit(inlineVelocityMinimum, inlineVelocityMaximum,
                        identity[inlineVelocityHeightId].toString().getIntValue() > 0
                            ? identity[inlineVelocityHeightId].toString().getIntValue() : inlineVelocityDefault);
}
void ProjectSession::setInlineVelocityHeight(const juce::ValueTree& identity, int height)
{
    height = juce::jlimit(inlineVelocityMinimum, inlineVelocityMaximum, height);
    if (!canAcceptMidiParts(identity) || inlineVelocityHeight(identity) == height) return;
    auto track = identity;
    track.setProperty(inlineVelocityHeightId, height, nullptr);
    modified = true;
}
bool ProjectSession::inlineEditing(const juce::ValueTree& identity) const
{
    return canAcceptMidiParts(identity) && static_cast<bool>(identity[inlineEditingId]);
}
bool ProjectSession::inlineVelocityLane(const juce::ValueTree& identity) const
{
    return inlineEditing(identity) && static_cast<bool>(identity[inlineVelocityId]);
}
void ProjectSession::setInlineEditing(const std::vector<juce::ValueTree>& identities, bool on)
{
    for (auto identity : identities)
        if (canAcceptMidiParts(identity) && inlineEditing(identity) != on)
        {
            if (on) identity.setProperty(inlineEditingId, true, nullptr);
            else identity.removeProperty(inlineEditingId, nullptr);
            modified = true;
        }
}
void ProjectSession::setInlineVelocityLane(const std::vector<juce::ValueTree>& identities, bool on)
{
    for (auto identity : identities)
        if (inlineEditing(identity) && inlineVelocityLane(identity) != on)
        {
            if (on) identity.setProperty(inlineVelocityId, true, nullptr);
            else identity.removeProperty(inlineVelocityId, nullptr);
            modified = true;
        }
}
bool ProjectSession::trackMuted(const juce::ValueTree& target) const
{
    if (target.isValid()) if (auto* track = resolveTrack(target)) return track->isMuted(false);
    return false;
}
bool ProjectSession::trackSoloed(const juce::ValueTree& target) const
{
    if (target.isValid()) if (auto* track = resolveTrack(target)) return track->isSolo(false);
    return false;
}
void ProjectSession::beginTrackStateGesture(bool solo)
{
    endTrackStateGesture();
    edit->getUndoManager().beginNewTransaction(solo ? "Paint track solo" : "Paint track mute");
    trackStateGesture = std::make_unique<te::Edit::UndoTransactionInhibitor>(*edit);
    gestureSolo = solo;
}
void ProjectSession::endTrackStateGesture()
{
    if (!trackStateGesture) return;
    trackStateGesture.reset();
    gestureSolo.reset();
    edit->getUndoManager().beginNewTransaction();
}
void ProjectSession::beginChannelGesture(const juce::String& name)
{
    endTrackStateGesture();
    channelGesture = true;
    edit->getUndoManager().beginNewTransaction(name);
    // The inhibitor keeps Tracktion's idle transaction timer from splitting one drag.
    trackStateGesture = std::make_unique<te::Edit::UndoTransactionInhibitor>(*edit);
    gestureSolo.reset();
}
void ProjectSession::endChannelGesture()
{
    if (!channelGesture) return;
    channelGesture = false;
    endTrackStateGesture();
    automationGestureEnded(); // D62: Touch ends with the drag
    releaseHeldAutomation(); // D61: the curve takes over again at the end of the drag
}
juce::Result ProjectSession::setTrackState(const std::vector<juce::ValueTree>& targets, bool solo, bool enabled)
{
    if (targets.empty()) return juce::Result::fail("No tracks selected.");
    for (const auto& target : targets)
        if (!target.isValid() || !resolveTrack(target)) return juce::Result::fail("Track no longer exists.");
    if (gestureSolo && *gestureSolo != solo) endTrackStateGesture();
    auto& history = edit->getUndoManager();
    if (!trackStateGesture) history.beginNewTransaction(solo ? "Change track solo" : "Change track mute");
    for (const auto& target : targets)
    {
        if ((solo ? trackSoloed(target) : trackMuted(target)) == enabled) continue;
        // AudioTrack's CachedValues deliberately have no UndoManager. Write their
        // authoritative Tracktion properties with the Edit history, not a UI flag.
        auto state = target;
        state.setProperty(solo ? te::IDs::solo : te::IDs::mute, enabled, &history);
        modified = true;
    }
    if (!trackStateGesture) history.beginNewTransaction();
    return juce::Result::ok();
}
bool ProjectSession::trackHasCustomColour(const juce::ValueTree& target) const
{
    if (auto* track = resolveTrack(target))
        return track->getColour().getAlpha() > 0;
    return false;
}
juce::Colour ProjectSession::trackColour(const juce::ValueTree& target) const
{
    auto* track = resolveTrack(target);
    if (track == nullptr) return defaultTrackColour;
    if (const auto colour = track->getColour(); colour.getAlpha() > 0)
        return colour;
    // Tracktion stores the colour through IDs::colour with the Edit UndoManager;
    // missing values and explicit transparent values both mean "no custom colour".
    // D52: derived, never written: leaving the folder or recolouring it updates the child.
    for (auto id = track->state[trackFolder::trackProperty].toString(); id.isNotEmpty(); id = folder(id).parent)
        if (const auto info = folder(id); info.colour.getAlpha() > 0) return info.colour;
    return defaultTrackColour;
}
bool ProjectSession::trackHasColour(const juce::ValueTree& target) const
{
    if (trackHasCustomColour(target)) return true;
    for (auto id = trackFolder(target); id.isNotEmpty(); id = folder(id).parent)
        if (folder(id).colour.getAlpha() > 0) return true;
    return false;
}
juce::Result ProjectSession::setTrackColour(const juce::ValueTree& identity, const juce::Colour& colour)
{
    if (colour.getAlpha() != 0xff) return juce::Result::fail("Track colour must be opaque.");
    for (auto* track : channelTracks(*edit))
        if (track->state == identity)
        {
            if (track->getColour() == colour) return juce::Result::ok();
            auto& history = edit->getUndoManager();
            history.beginNewTransaction("Choose track colour");
            track->setColour(colour);
            history.beginNewTransaction();
            modified = true;
            return juce::Result::ok();
        }
    return juce::Result::fail("Track no longer exists.");
}
juce::Result ProjectSession::resetTrackColour(const juce::ValueTree& identity)
{
    for (auto* track : channelTracks(*edit))
        if (track->state == identity)
        {
            if (!trackHasCustomColour(identity)) return juce::Result::ok();
            auto& history = edit->getUndoManager();
            history.beginNewTransaction("Reset track colour");
            track->setColour(juce::Colour());
            history.beginNewTransaction();
            modified = true;
            return juce::Result::ok();
        }
    return juce::Result::fail("Track no longer exists.");
}
juce::Result ProjectSession::randomiseTrackColours(const std::vector<juce::ValueTree>& identities)
{
    std::vector<te::AudioTrack*> targets;
    for (auto* track : channelTracks(*edit))
        if (std::find(identities.begin(), identities.end(), track->state) != identities.end()) targets.push_back(track);
    if (targets.empty()) return juce::Result::fail("Select one or more tracks first.");
    const auto colours = randomColours(targets.size());
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(targets.size() == 1 ? "Random track colour" : "Random track colours");
    for (size_t i = 0; i < targets.size(); ++i) targets[i]->setColour(colours[i]);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::renameTrack(const juce::ValueTree& identity, const juce::String& name)
{
    const auto trimmed = name.trim();
    if (trimmed.isEmpty()) return juce::Result::fail("Enter a track name.");
    for (auto* track : channelTracks(*edit))
        if (track->state == identity)
        {
            if (trackRole::read(track->state) == TrackRole::master) return juce::Result::fail("The master keeps its name.");
            if (track->getName() == trimmed) return juce::Result::ok();
            edit->getUndoManager().beginNewTransaction("Rename track");
            track->setName(trimmed);
            // The aux bus name follows an FX return so sends read the same channel name.
            if (auto* ret = findAuxReturn(*track)) edit->setAuxBusName(auxBusOf(*ret), trimmed);
            modified = true;
            return juce::Result::ok();
        }
    return juce::Result::fail("Track no longer exists.");
}
juce::Result ProjectSession::deleteTrack(const juce::ValueTree& identity)
{
    return deleteTracks({identity});
}
juce::Result ProjectSession::deleteTracks(const std::vector<juce::ValueTree>& identities, bool disconnectIncoming)
{
    if (identities.empty()) return juce::Result::fail("Select a track to delete.");
    const auto all = channelTracks(*edit);
    juce::Array<te::AudioTrack*> targets;
    for (const auto& identity : identities)
    {
        te::AudioTrack* found = nullptr;
        for (auto* track : all) if (track->state == identity) { found = track; break; }
        if (!found) return juce::Result::fail("Track no longer exists.");
        // The master is the end of the signal path: it is never deleted, only replaced by a
        // document that has none (a legacy project reopened).
        if (trackRole::read(found->state) == TrackRole::master)
            return juce::Result::fail("The master track cannot be deleted.");
        targets.addIfNotAlreadyThere(found);
    }
    // Never cut incoming routes silently: name the sources and require an explicit disconnect.
    if (!disconnectIncoming)
        for (auto* track : targets)
        {
            const auto targetRole = trackRole::read(track->state);
            if (targetRole == TrackRole::hybrid) continue;
            juce::StringArray incoming;
            for (auto* other : all)
            {
                if (other == track || targets.contains(other)) continue;
                if (targetRole == TrackRole::bus && other->getOutput().getDestinationTrack() == track)
                    incoming.add(other->getName());
                if (targetRole == TrackRole::fx || targetRole == TrackRole::bus)
                    if (auto* ret = findAuxReturn(*track); ret != nullptr && findAuxSend(*other, auxBusOf(*ret)) != nullptr)
                        incoming.addIfNotAlreadyThere(other->getName());
            }
            if (!incoming.isEmpty())
                return juce::Result::fail(juce::String(targetRole == TrackRole::fx ? "FX return " : "Bus ")
                    + "\"" + track->getName() + "\" still receives from " + incoming.joinIntoString(", ")
                    + ". Disconnect those routes explicitly before deleting it.");
        }
    edit->getUndoManager().beginNewTransaction(identities.size() == 1 ? "Delete track" : "Delete tracks");
    return deleteTracksInTransaction(identities, disconnectIncoming);
}
juce::Result ProjectSession::deleteTracksInTransaction(const std::vector<juce::ValueTree>& identities, bool disconnectIncoming)
{
    const auto all = channelTracks(*edit);
    juce::Array<te::AudioTrack*> targets;
    for (const auto& identity : identities)
        for (auto* track : all) if (track->state == identity) { targets.addIfNotAlreadyThere(track); break; }
    // Defensive: no path (folder deletion included) may remove the master channel.
    targets.removeIf([](auto* track) { return trackRole::read(track->state) == TrackRole::master; });
    if (targets.isEmpty()) return juce::Result::ok();
    stop();
    for (auto* track : targets)
    {
        if (pendingTrack == track->state) cancelInstrumentLoad();
        for (auto* plugin : track->pluginList) plugin->flushPluginStateToValueTree();
        if (auto* plugin = instrument(track)) plugin->windowState->closeWindowExplicitly();
    }
    if (disconnectIncoming)
        for (auto* track : targets)
        {
            if (trackRole::read(track->state) == TrackRole::bus)
                for (auto* other : channelTracks(*edit))
                    if (other != track && other->getOutput().getDestinationTrack() == track)
                        routeToMainOutput(*other);
            if (const auto kind = trackRole::read(track->state); kind == TrackRole::fx || kind == TrackRole::bus)
                if (auto* ret = findAuxReturn(*track))
                    for (auto* other : channelTracks(*edit))
                        if (other != track)
                            if (auto* send = findAuxSend(*other, auxBusOf(*ret)))
                                send->deleteFromParent();
        }
    // The selection left after the delete is what the user still has selected, never a stand-in such as the master.
    std::vector<juce::ValueTree> survivors;
    for (const auto& selected : trackSelection)
        if (std::none_of(targets.begin(), targets.end(), [&](auto* track) { return track->state == selected; }))
            survivors.push_back(selected);
    const bool activeDeleted = std::any_of(targets.begin(), targets.end(), [&](auto* track) { return track->state == activeTrack; });
    for (auto* track : targets) edit->deleteTrack(track);
    // D58: a deleted source or host takes its sidechain links with it, in this undo step.
    pruneSidechains();
    // Deleting a channel shifts the ordinals of every channel after it.
    reconcileRouting();
    resetMeterClient();
    restoreSelection();
    if (activeDeleted) setActiveTrack(survivors.empty() ? juce::ValueTree() : survivors.front());
    modified = true;
    return updateLowLatency();
}

void ProjectSession::writeDocumentViewState(juce::ValueTree state)
{
    state.setProperty("composerSchemaVersion", 3, nullptr);
    // F03 view state: on the document root, with no undo manager, so it reopens with the project
    // without entering the history or the dirty flag.
    state.setProperty("composerEditorOpen", documentEditorOpenState, nullptr);
    state.setProperty("composerEditorHeight", documentEditorHeightState, nullptr);
    state.setProperty("composerRacksHeight", documentRacksHeightState, nullptr);
    state.setProperty("composerTempoTrackHeight", tempoTrackHeightState, nullptr);
    state.setProperty("composerTempoTrackCollapsed", tempoTrackCollapsedState, nullptr);
    state.setProperty("composerMixerShown", mixerShownState, nullptr);
    state.setProperty("composerRacksShown", racksShownState, nullptr);
    state.setProperty("composerMixerSections", mixerSectionsState, nullptr);
    juce::StringArray mixerCollapsed;
    for (const auto& id : mixerCollapsedState) if (findFolderTree(id).isValid()) mixerCollapsed.add(id);
    state.setProperty("composerMixerCollapsed", mixerCollapsed.joinIntoString(" "), nullptr);
    state.setProperty("composerArrangementZoom", viewZoomState.arrangementPixelsPerBeat, nullptr);
    state.setProperty("composerRollZoom", viewZoomState.rollPixelsPerQuarter, nullptr);
    state.setProperty("composerRollRowHeight", viewZoomState.rollRowHeight, nullptr);
    state.setProperty("composerWaveformZoom", waveformZoomState, nullptr);
    state.setProperty("composerShowGainLines", showGainLinesState, nullptr);
    state.setProperty("composerShowEditorGainLines", showEditorGainLinesState, nullptr);
    const auto& fits = arrangementFitsState;
    const ArrangementFit* fitSlots[] { &fits.beforeWidth, &fits.afterWidth, &fits.beforeHeight, &fits.afterHeight };
    for (int i = 0; i < 4; ++i) state.setProperty(fitProperties[i], fitText(*fitSlots[i]), nullptr);
    state.setProperty("composerChordLaneHeight", chordLaneView.height, nullptr);
    state.setProperty("composerChordLaneCollapsed", chordLaneView.collapsed, nullptr);
    state.setProperty("composerChordLaneArmed", chordLaneView.armed, nullptr);
    state.setProperty("composerChordLaneShown", chordLaneView.shown, nullptr);
    state.setProperty("composerTransposeLaneHeight", transposeLaneView.height, nullptr);
    state.setProperty("composerTransposeLaneCollapsed", transposeLaneView.collapsed, nullptr);
    state.setProperty("composerTransposeLaneShown", transposeLaneView.shown, nullptr);
    state.setProperty("composerRollFold", static_cast<int>(chordRollState.fold), nullptr);
    state.setProperty("composerRollScaleRows", chordRollState.scaleRows, nullptr);
    state.setProperty("composerRollTransposeRow", chordRollState.transposeRow, nullptr);
    state.removeProperty("composerRollChordTones", nullptr); // CHORD TONES retired (2026-11-13).
    writeChordWriteState(state);
    for (auto lane : state.getChildWithName(markerLaneList))
    {
        const auto id = lane[markerLaneId].toString();
        lane.setProperty(markerLaneHeightId, markerLaneHeight(id), nullptr);
        lane.setProperty(markerLaneCollapsedId, markerLaneCollapsed(id), nullptr);
    }
    state.setProperty("composerPlayStartMode",
        playStartModeState == PlayStartMode::previousStart ? "previousStart" : "resume", nullptr);
    state.setProperty("composerGridMode", juce::StringArray { "free", "auto", "fixed" }[static_cast<int>(gridState.mode)], nullptr);
    state.setProperty("composerGridValue", gridState.value, nullptr);
    state.setProperty("composerGridFeel", juce::StringArray { "straight", "triplet", "dotted" }[static_cast<int>(gridState.feel)], nullptr);
    state.setProperty("composerRulerRows", rulerRowsState, nullptr);
    for (int field = 0; field < 2; ++field)
        state.setProperty("composerTransportFormat" + juce::String(field), static_cast<int>(transportFormats[static_cast<size_t>(field)]), nullptr);
    if (clip) state.setProperty("composerSelectedPart", te::EditItemID::fromID(clip->state).toString(), nullptr);
    else state.removeProperty("composerSelectedPart", nullptr);
    {
        juce::StringArray ids;
        for (const auto& part : selectedParts()) ids.add(te::EditItemID::fromID(part).toString());
        if (ids.size() > 1) state.setProperty("composerSelectedParts", ids.joinIntoString(" "), nullptr);
        else state.removeProperty("composerSelectedParts", nullptr);
    }
    if (activeTrack.isValid())
        state.setProperty("composerSelectedTrack", te::EditItemID::fromID(activeTrack).toString(), nullptr);
    else state.removeProperty("composerSelectedTrack", nullptr);
}

juce::Result ProjectSession::save(const juce::File& file)
{
    if (audioImportJob) return juce::Result::fail("Wait for the audio import to finish, or cancel it, before saving.");
    endTrackStateGesture();
    releaseHeldAutomation(); // D61: a hand hold's bypass is never saved
    stop();
    endTakeSolos(); // D76: the document keeps the comp
    for (auto* p : te::getAllPlugins(*edit, false)) p->flushPluginStateToValueTree();
    writeDocumentViewState(edit->state);
    // D05: the document is a package; a legacy flat file becomes one, its original kept as -legacy.
    const auto previousRoot = mediaRoot();
    if (auto result = projectPackage::save(file, previousRoot,
            [this](const juce::File& xml) { return te::EditFileOperations(*edit).writeToFile(xml, false); });
        result.failed())
        return result;
    edit->editFileRetriever = [xml = projectPackage::editFile(file)] { return xml; };
    documentFile = file;
    adoptMediaRoot(previousRoot);
    removeUnusedWarpCopies(); // D73
    rememberDocument(file);
    edit->resetChangedStatus();
    modified = false;
    retireRecovery();
    pluginsShownSinceSave.clear(); // plugin editors count again from here; an editor still open keeps counting
    for (auto* p : te::getAllPlugins(*edit, false))
        if (p->windowState != nullptr && p->windowState->isWindowShowing()) pluginsShownSinceSave.add(p->itemID);
    return juce::Result::ok();
}

juce::Result ProjectSession::open(const juce::File& file)
{
    endTrackStateGesture();
    juce::ValueTree state;
    if (auto result = readDocument(file, state); result.failed()) return result;
    te::Edit::Options options { *engine, state, te::ProjectItemID::createNewID(te::ProjectID {}) };
    options.editFileRetriever = [xml = projectPackage::editFile(file)] { return xml; };
    // D05: while the Edit builds, media resolves inside the package being opened.
    options.filePathResolver = [root = projectPackage::isPackage(file) ? file : juce::File()](const juce::String& stored)
    { return projectPackage::resolve(root, stored); };
    return adoptOpened(te::Edit::createEdit(std::move(options)), file);
}

std::shared_ptr<te::EditLoader::Handle> ProjectSession::openAsync(const juce::File& file, std::function<void(juce::Result)> done, juce::File recoveredFrom)
{
    JUCE_ASSERT_MESSAGE_THREAD
    endTrackStateGesture();
    juce::ValueTree state;
    if (auto result = readDocument(file, state); result.failed()) { done(result); return {}; }
    te::Edit::Options options { *engine, state, te::ProjectItemID::createNewID(te::ProjectID {}) };
    options.editFileRetriever = [xml = projectPackage::editFile(file)] { return xml; };
    // D05: while the Edit builds, media resolves inside the package being opened.
    options.filePathResolver = [root = projectPackage::isPackage(file) ? file : juce::File()](const juce::String& stored)
    { return projectPackage::resolve(root, stored); };
    const std::weak_ptr<int> alive = lifetime;
    auto pending = std::make_shared<PendingOpen>();
    pendingOpen = pending;
    return te::EditLoader::loadEdit(std::move(options), [this, alive, pending, file, recoveredFrom, done = std::move(done)](std::unique_ptr<te::Edit> loaded)
    {
        // On the loader thread: only park the Edit. The message thread adopts it; if the session has gone
        // by then, its destructor already freed the parked Edit while the engine existed.
        { const std::scoped_lock hold(pending->lock); pending->edit = std::move(loaded); }
        juce::MessageManager::callAsync([this, alive, pending, file, recoveredFrom, done]
        {
            if (alive.expired()) return;
            std::unique_ptr<te::Edit> built;
            { const std::scoped_lock hold(pending->lock); built = std::move(pending->edit); }
            if (pendingOpen == pending) pendingOpen.reset();
            done(adoptOpened(std::move(built), file, recoveredFrom));
        });
    });
}

juce::Result ProjectSession::readDocument(const juce::File& file, juce::ValueTree& state)
{
    std::unique_ptr<juce::XmlElement> xml;
    if (const auto result = documentXml::read(projectPackage::editFile(file), xml); result.failed()) return result;
    if (!xml || !xml->hasTagName("EDIT")
        || !juce::isPositiveAndNotGreaterThan(xml->getIntAttribute("composerSchemaVersion"), 3))
        return juce::Result::fail("Unrecognised format. Open a Clef project or a legacy .composer document.");
    state = juce::ValueTree::fromXml(*xml);
    if (auto result = articulation::validate(state, state); result.failed()) return result;
    if (auto result = directions::validateTree(state); result.failed()) return result;
    // Validate audio positions before Tracktion constructs clips and normalises invalid values.
    for (auto track : state)
        if (track.hasType(te::IDs::TRACK))
            for (auto item : track)
                if (item.hasType(te::IDs::AUDIOCLIP))
                {
                    const double start = item[te::IDs::start], length = item[te::IDs::length], offset = item[te::IDs::offset];
                    if (!std::isfinite(start) || !std::isfinite(length) || !std::isfinite(offset)
                        || start < 0 || length <= 0 || offset < 0
                        || start + length > te::Edit::getMaximumEditEnd().inSeconds())
                        return juce::Result::fail("Invalid audio clip position, offset or length.");
                }
    return juce::Result::ok();
}

juce::Result ProjectSession::adoptOpened(std::unique_ptr<te::Edit> candidate, const juce::File& file, const juce::File& recoveredFrom)
{
    JUCE_ASSERT_MESSAGE_THREAD
    if (!candidate)
        return juce::Result::fail("Could not read the document.");
    te::MidiClip::Ptr midi;
    for (auto* track : channelTracks(*candidate))
        for (auto* item : track->getClips())
        {
            auto* found = dynamic_cast<te::MidiClip*>(item);
            if (!found)
            {
                if (!dynamic_cast<te::WaveAudioClip*>(item))
                    return juce::Result::fail("Unsupported clip type in project.");
                const auto range = item->getPosition().time;
                if (!std::isfinite(range.getStart().inSeconds()) || !std::isfinite(range.getEnd().inSeconds())
                    || range.getStart().inSeconds() < 0 || range.getLength().inSeconds() <= 0
                    || range.getEnd() > te::Edit::getMaximumEditEnd())
                    return juce::Result::fail("Invalid audio clip position or length.");
                continue;
            }
            const auto length = clipBeats(*found);
            const auto start = candidate->tempoSequence.toBeats(found->getPosition().time.getStart()).inBeats();
            if (!std::isfinite(start) || start < 0 || !std::isfinite(length) || length <= 0 || start + length > 1000000)
                return juce::Result::fail("Invalid part position or length.");
            for (auto* note : found->getSequence().getNotes())
                if (auto result = validate({ note->getStartBeat().inBeats(), note->getLengthBeats().inBeats(),
                                            note->getNoteNumber(), note->getVelocity() }, length); result.failed())
                    return result;
            if (!midi) midi = found;
        }
    if (auto* markerTrack = candidate->getMarkerTrack())
        for (auto* item : markerTrack->getClips())
        {
            const auto range = item->getPosition().time;
            if (!std::isfinite(range.getStart().inSeconds()) || !std::isfinite(range.getEnd().inSeconds())
                || range.getStart().inSeconds() < 0 || range.getEnd() > te::Edit::getMaximumEditEnd())
                return juce::Result::fail("Invalid marker position.");
        }
    if (auto result = directions::validateStored(*candidate); result.failed()) return result;
    candidate->state.setProperty("composerSchemaVersion", 3, nullptr);
    // Track construction during Undo must not lazily create the scene tree through the undo manager.
    candidate->getSceneList();
    candidate->getUndoManager().clearUndoHistory();
    candidate->resetChangedStatus();
    cancelInstrumentLoad();
    stop();
    resetMeterClient();
    clip = nullptr;
    chase::Registry::instance().clear();
    chordPlayback::Registry::instance().clear();
    transpose::Registry::instance().clear();
    chordAuditioned.clear();
    armMacroMap({}, {}); // D59.2: map mode listens to the old edit's parameters
    automationTouch.reset(); lastTouched = nullptr; // D61: the touch watcher listens to the old edit
    endTrackStateGesture(); tapSequence.reset(); tapInhibitor.reset(); // F06: no undo hold may outlive the old edit
    midiPreviewState.reset(); // D102: the preview's undo hold belongs to the old edit
    cancelAudioImport(); // D05: an import belongs to the old document
    retireRecovery();
    forgetUntitledMedia();
    edit = std::move(candidate);
    documentFile = recoveredFrom == juce::File() ? file : juce::File();
    if (recoveredFrom != juce::File()) untitledMedia = file;
    installMediaResolver(*edit);
    adoptCrossfades(*edit); // D70: older overlaps keep summing
    adoptEarlierStretch(*edit); // D75: a stretch kept as Tracktion's speed becomes the part's ratio
    resumeWarpRenders(); // D73: a warped copy missing on open is rendered again; D75: a stretched one too
    resetCapture(); // D65: nothing played into another document is offered here
    unavailableArticulationsReported.clear();
    midi::opaqueMidiEncountered = false;
    watchParameterTouches();
    clip = midi;
    // D29: a document saved before the master existed gains one, and every channel still feeding
    // the hardware directly is routed into it. This happens before the history is cleared: it is an
    // import-time conversion, so the master cannot be undone away while routes point at it.
    masterCreated = ensureMasterTrack();
    const bool masterNeutralised = neutraliseEngineMaster();
    ensureBusReturns();
    assignTrackKinds();
    dropMacroModulations();
    // D45: markers without a lane of this document (an edit made elsewhere) join the first lane,
    // created when there is none; like the master, this is an import-time conversion.
    bool markersAdopted = false;
    for (const auto& m : markers())
    {
        const auto lanes = markerLanes();
        if (std::any_of(lanes.begin(), lanes.end(), [&m](const marker::Lane& l) { return l.id == m.lane; })) continue;
        juce::String target = lanes.empty() ? juce::String() : lanes.front().id;
        if (target.isEmpty()) target = appendMarkerLane("Markers");
        if (auto* found = markerClip(m.id)) found->state.setProperty(markerLane, target, nullptr);
        markersAdopted = true;
    }
    if (masterCreated || markersAdopted || masterNeutralised)
    {
        edit->getUndoManager().clearUndoHistory();
        edit->resetChangedStatus();
    }
    setActiveTrack({});
    restoreSelection();
    // F03: the view state saved with the document comes back: selected part, editor panel, play mode.
    restoreDocumentViewState();
    reconcileAra(); // D87: ARA parts whose plugin is not here play their original file (after the media root is known)
    reconcileFreezes(true); // D81: a frozen track without its file is unfrozen; files no track names go
    disabledGeneration = ~std::uint64_t {};
    reconcileDisabled(); // D83
    if (recoveredFrom == juce::File()) rememberDocument(file);
    else
    {
        recoverySlot = recoveredFrom.getParentDirectory();
        recoveryOriginal = recovery::originalFile(recoveredFrom);
        takeSolos.clear();
        reconcileAudioTakes(nullptr);
        recoveryNotice = restoreInterruptedAudio(recoveredFrom);
    }
    reconcileRouting();
    updateAudioInputs();
    edit->resetChangedStatus();
    loopEnabled = false;
    edit->getTransport().looping = false;
    applyMetronome();
    // A migrated document stays modified until the added master, routes and marker lane are saved.
    modified = masterCreated || markersAdopted || recoveredFrom != juce::File();
    pluginsShownSinceSave.clear();
    refreshMidiChase();
    updateLowLatency();
    // Build the playback graph now (plugins prepared, sample libraries loading) instead of on Tracktion's
    // deferred restart timer, so the whole cost lands inside the open and not after the window appears.
    edit->dispatchPendingUpdatesSynchronously();
    edit->getTransport().ensureContextAllocated();
    return juce::Result::ok();
}

juce::Result ProjectSession::importMidi(const juce::File& file)
{
    if (!file.existsAsFile() || file.getSize() > 64 * 1024 * 1024)
        return juce::Result::fail("MIDI file missing or larger than 64 MB.");
    juce::FileInputStream input(file);
    juce::MidiFile midi;
    int type = 0;
    if (!input.openedOk() || !midi.readFrom(input, false, &type) || type == 2 || midi.getTimeFormat() <= 0)
        return juce::Result::fail("Import MIDI format 0 or 1 with PPQ timing; SMPTE and format 2 are not supported.");
    // JUCE decodes channel messages without enforcing their 7-bit data-byte range.
    for (int track = 0; track < midi.getNumTracks(); ++track)
        for (const auto* event : *midi.getTrack(track))
        {
            const auto& message = event->message;
            const auto* bytes = message.getRawData();
            if (bytes[0] >= 0x80 && bytes[0] < 0xf0)
                for (int i = 1; i < message.getRawDataSize(); ++i)
                    if (bytes[i] > 127) return juce::Result::fail("Invalid MIDI data byte: expected a value from 0 to 127.");
        }
    const double ppq = midi.getTimeFormat();
    auto candidate = te::createEmptyEdit(*engine, {});
    if (!candidate) return juce::Result::fail("Could not create the MIDI project.");
    candidate->tempoSequence.getTempo(0)->setBpm(120);
    candidate->tempoSequence.getTempo(0)->setCurve(1.0f);
    juce::MidiMessageSequence tempos;
    midi.findAllTempoEvents(tempos);
    for (int i = 0; i < tempos.getNumEvents(); ++i)
    {
        const auto& message = tempos.getEventPointer(i)->message;
        const double bpm = 60.0 / message.getTempoSecondsPerQuarterNote();
        if (!std::isfinite(bpm) || bpm < te::TempoSetting::minBPM || bpm > te::TempoSetting::maxBPM)
            return juce::Result::fail("MIDI tempo outside the supported 20-300 BPM range.");
        const auto beat = te::BeatPosition::fromBeats(message.getTimeStamp() / ppq);
        if (beat.inBeats() == 0) candidate->tempoSequence.getTempo(0)->setBpm(bpm);
        else candidate->tempoSequence.insertTempo(beat, bpm, 1.0f);
    }
    // D43: any meter and any sequence of meter changes is accepted; they land on the document's own
    // meter map, so the bar grid, the click accent and a later export all agree with the source file.
    juce::MidiMessageSequence signatures;
    midi.findAllTimeSigEvents(signatures);
    std::vector<meter::Change> meters;
    for (int i = 0; i < signatures.getNumEvents(); ++i)
    {
        int numerator = 0, denominator = 0;
        signatures.getEventPointer(i)->message.getTimeSignatureInfo(numerator, denominator);
        if (!meter::isValid(numerator, denominator))
            return juce::Result::fail("A MIDI time signature is outside 1-64 over 1, 2, 4, 8, 16 or 32.");
        const auto beat = signatures.getEventPointer(i)->message.getTimeStamp() / ppq;
        if (!std::isfinite(beat) || beat < 0 || beat > 1000000.0)
            return juce::Result::fail("A MIDI time signature is placed outside the project.");
        // A later event at the same beat replaces the earlier one, exactly as a MIDI player would read it.
        const auto snapped = std::round(beat);
        if (!meters.empty() && std::abs(snapped - meters.back().startBeat) < 1.0e-9)
            meters.back() = { snapped, numerator, denominator };
        else
            meters.push_back({ snapped, numerator, denominator });
    }
    std::stable_sort(meters.begin(), meters.end(), [](const meter::Change& a, const meter::Change& b)
    { return a.startBeat < b.startBeat; });
    // A document always owns a meter at beat 0, even when the file never states one.
    if (meters.empty() || meters.front().startBeat > 1.0e-9)
        meters.insert(meters.begin(), { 0, 4, 4 });
    for (const auto& change : meters)
    {
        auto setting = change.startBeat <= 0 ? te::TimeSigSetting::Ptr(candidate->tempoSequence.getTimeSig(0))
                                            : candidate->tempoSequence.insertTimeSig(te::BeatPosition::fromBeats(change.startBeat));
        if (setting == nullptr) return juce::Result::fail("Could not create the bar from the MIDI file.");
        setting->numerator = change.numerator;
        setting->denominator = change.denominator;
    }
    te::MidiClip::Ptr first;
    // D45: Marker and Cue point meta events from every track become point markers on one new lane.
    std::vector<std::pair<double, juce::String>> importedMarkers;
    for (int i = 0; i < midi.getNumTracks(); ++i)
        for (const auto* event : *midi.getTrack(i))
            if (const auto& message = event->message; message.isMetaEvent() && (message.getMetaEventType() == 6 || message.getMetaEventType() == 7))
            {
                const auto beat = message.getTimeStamp() / ppq;
                if (!std::isfinite(beat) || beat < 0 || beat > 1000000.0)
                    return juce::Result::fail("A MIDI marker is placed outside the project.");
                importedMarkers.push_back({ beat, message.getTextFromTextMetaEvent().trim() });
            }
    for (int i = 0; i < midi.getNumTracks(); ++i)
    {
        const auto& source = *midi.getTrack(i);
        juce::String name = "Track " + juce::String(i + 1);
        for (int e = 0; e < source.getNumEvents(); ++e)
            if (source.getEventPointer(e)->message.isTrackNameEvent())
                name = source.getEventPointer(e)->message.getTextFromTextMetaEvent();
        for (int channel = 1; channel <= 16; ++channel)
        {
            juce::MidiMessageSequence sequence;
            source.extractMidiChannelMessages(channel, sequence, false);
            if (channel == 1) source.extractSysExMessages(sequence);
            if (sequence.getNumEvents() == 0) continue;
            sequence.sort();
            std::array<bool, 128> active {};
            for (int e = 0; e < sequence.getNumEvents(); ++e)
            {
                const auto& message = sequence.getEventPointer(e)->message;
                if (message.isNoteOn())
                {
                    if (active[static_cast<size_t>(message.getNoteNumber())])
                        return juce::Result::fail("Overlapping notes with the same pitch and channel: separate them before importing.");
                    active[static_cast<size_t>(message.getNoteNumber())] = true;
                }
                else if (message.isNoteOff()) active[static_cast<size_t>(message.getNoteNumber())] = false;
            }
            if (std::any_of(active.begin(), active.end(), [](bool value) { return value; }))
                return juce::Result::fail("The MIDI file has notes without a note-off.");
            sequence.updateMatchedPairs();
            for (int e = 0; e < sequence.getNumEvents(); ++e)
            {
                auto* event = sequence.getEventPointer(e);
                const auto time = event->message.getTimeStamp() / ppq;
                if (!std::isfinite(time) || time < 0 || time > 1000000)
                    return juce::Result::fail("MIDI position outside the project limits.");
                if (event->message.isNoteOn()
                    && (!event->noteOffObject || event->noteOffObject->message.getTimeStamp() <= event->message.getTimeStamp()))
                    return juce::Result::fail("The MIDI file has notes without a note-off or with zero length.");
                event->message.setTimeStamp(time);
            }
            // Match again after converting all event timestamps to beats.
            sequence.updateMatchedPairs();
            candidate->ensureNumberOfAudioTracks(te::getAudioTracks(*candidate).size() + 1);
            auto* track = te::getAudioTracks(*candidate).getLast();
            track->setName(name + " | ch " + juce::String(channel));
            // Round up to the end of the bar that holds the last event, in the imported meter.
            auto length = meter::barLength(meters.front());
            for (const auto& bar : meter::barsBetween(meters, 0, sequence.getEndTime() + 1.0e-9))
                length = bar.start + bar.length;
            if (!validPartRange(*candidate, 0, length))
                return juce::Result::fail("The MIDI length exceeds the engine's time limit.");
            auto part = te::insertMIDIClip(*track, name, candidate->tempoSequence.toTime(
                te::BeatRange { te::BeatPosition(), te::BeatPosition::fromBeats(length) }));
            if (!part) return juce::Result::fail("Could not create a part from the MIDI file.");
            part->getSequence().setMidiChannel(te::MidiChannel(static_cast<uint8_t>(channel)));
            part->getSequence().importMidiSequence(sequence, nullptr, te::TimePosition(), nullptr);
            for (auto* note : part->getSequence().getNotes())
                if (auto result = validate({note->getStartBeat().inBeats(), note->getLengthBeats().inBeats(),
                                           note->getNoteNumber(), note->getVelocity()}, length); result.failed()) return result;
            if (!first) first = part;
        }
    }
    if (!first) return juce::Result::fail("The file has no importable MIDI events.");
    candidate->state.setProperty("composerSchemaVersion", 3, nullptr);
    // Track construction during Undo must not lazily create the scene tree through the undo manager.
    candidate->getSceneList();
    candidate->getUndoManager().clearUndoHistory();
    cancelInstrumentLoad();
    stop();
    clip = nullptr;
    chase::Registry::instance().clear();
    chordPlayback::Registry::instance().clear();
    transpose::Registry::instance().clear();
    chordAuditioned.clear();
    armMacroMap({}, {}); // D59.2: map mode listens to the old edit's parameters
    automationTouch.reset(); lastTouched = nullptr; // D61: the touch watcher listens to the old edit
    endTrackStateGesture(); tapSequence.reset(); tapInhibitor.reset(); // F06: no undo hold may outlive the old edit
    midiPreviewState.reset(); // D102: the preview's undo hold belongs to the old edit
    cancelAudioImport(); // D05: an import belongs to the old document
    retireRecovery();
    forgetUntitledMedia();
    edit = std::move(candidate);
    documentFile = juce::File();
    installMediaResolver(*edit);
    adoptCrossfades(*edit); // D70: older overlaps keep summing
    adoptEarlierStretch(*edit); // D75: a stretch kept as Tracktion's speed becomes the part's ratio
    resumeWarpRenders(); // D73: a warped copy missing on open is rendered again; D75: a stretched one too
    resetCapture(); // D65: nothing played into another document is offered here
    unavailableArticulationsReported.clear();
    midi::opaqueMidiEncountered = false;
    watchParameterTouches();
    clip = first;
    setActiveTrack(clip->getTrack()->state);
    documentFile = juce::File();
    modified = true;
    resetDocumentViewState();
    if (!importedMarkers.empty())
    {
        juce::String lane;
        addMarkerLane(file.getFileNameWithoutExtension().isNotEmpty() ? file.getFileNameWithoutExtension() : "Markers", &lane);
        for (const auto& [beat, name] : importedMarkers)
        {
            int id = 0;
            if (addMarker(lane, beat, beat, false, &id).failed() || name.isEmpty()) continue;
            if (auto m = markerById(id)) { m->name = name; updateMarker(id, *m, "Import marker"); }
        }
        edit->getUndoManager().clearUndoHistory();
    }
    refreshMidiChase();
    updateLowLatency();
    return juce::Result::ok();
}

juce::Result ProjectSession::exportMidi(const juce::File& file)
{
    constexpr int ppq = 9600;
    juce::MidiFile midi;
    midi.setTicksPerQuarterNote(ppq);
    juce::MidiMessageSequence conductor;
    // D43: every meter change of the document is written where it happens, never a fixed 4/4.
    for (auto* signature : edit->tempoSequence.getTimeSigs())
    {
        auto message = juce::MidiMessage::timeSignatureMetaEvent(signature->numerator.get(), signature->denominator.get());
        message.setTimeStamp(std::round(signature->getStartBeat().inBeats() * ppq));
        conductor.addEvent(message);
    }
    for (auto* tempo : edit->tempoSequence.getTempos())
    {
        auto message = juce::MidiMessage::tempoMetaEvent(juce::roundToInt(60000000.0 / tempo->getBpm()));
        message.setTimeStamp(std::round(tempo->getStartBeat().inBeats() * ppq));
        conductor.addEvent(message);
    }
    // D45: markers leave as Marker meta events; a range also marks its end with a Cue point.
    for (const auto& m : markers())
    {
        auto start = juce::MidiMessage::textMetaEvent(6, m.name);
        start.setTimeStamp(std::round(m.start * ppq));
        conductor.addEvent(start);
        if (!m.range) continue;
        auto end = juce::MidiMessage::textMetaEvent(7, m.name);
        end.setTimeStamp(std::round(m.end * ppq));
        conductor.addEvent(end);
    }
    // Meters, tempos and markers share one conductor track, so they must leave here in tick order.
    conductor.sort();
    midi.addTrack(conductor);
    for (auto* track : channelTracks(*edit))
    {
        juce::MidiMessageSequence sequence;
        struct NoteRange { int channel, pitch; double start, end; };
        std::vector<NoteRange> ranges;
        sequence.addEvent(juce::MidiMessage::textMetaEvent(3, track->getName()));
        for (auto* item : track->getClips())
            if (auto* part = dynamic_cast<te::MidiClip*>(item))
            {
                const auto start = edit->tempoSequence.toBeats(part->getPosition().time.getStart()).inBeats();
                const int channel = part->getSequence().getMidiChannel().getChannelNumber();
                for (auto* note : part->getSequence().getNotes())
                {
                    const auto down = std::round((start + note->getStartBeat().inBeats()) * ppq);
                    const auto up = std::round((start + note->getEndBeat().inBeats()) * ppq);
                    if (up <= down) return juce::Result::fail("A note is shorter than the MIDI resolution of 1/9600 of a quarter.");
                    ranges.push_back({channel, note->getNoteNumber(), down, up});
                    auto on = juce::MidiMessage::noteOn(channel, note->getNoteNumber(), static_cast<juce::uint8>(note->getVelocity()));
                    auto off = juce::MidiMessage::noteOff(channel, note->getNoteNumber(), static_cast<juce::uint8>(note->getNoteOffVelocity()));
                    on.setTimeStamp(down); off.setTimeStamp(up);
                    sequence.addEvent(on); sequence.addEvent(off);
                }
                auto events = part->getSequence().exportToPlaybackMidiSequence(*part, te::MidiList::TimeBase::beatsRaw, false);
                for (int e = 0; e < events.getNumEvents(); ++e)
                {
                    auto message = events.getEventPointer(e)->message;
                    if (message.isNoteOnOrOff()) continue;
                    message.setTimeStamp(std::round((start + message.getTimeStamp()) * ppq));
                    sequence.addEvent(message);
                }
            }
        std::sort(ranges.begin(), ranges.end(), [](const auto& a, const auto& b)
        { return std::tie(a.channel, a.pitch, a.start) < std::tie(b.channel, b.pitch, b.start); });
        for (size_t i = 1; i < ranges.size(); ++i)
            if (ranges[i].channel == ranges[i-1].channel && ranges[i].pitch == ranges[i-1].pitch && ranges[i].start < ranges[i-1].end)
                return juce::Result::fail("Overlapping notes with the same pitch and channel on one track: separate them before exporting.");
        midi.addTrack(sequence);
    }
    juce::TemporaryFile temporary(file);
    {
        juce::FileOutputStream output(temporary.getFile());
        if (!output.openedOk() || !midi.writeTo(output, 1))
            return juce::Result::fail("MIDI export failed.");
        output.flush();
        if (output.getStatus().failed()) return output.getStatus();
    }
    if (!temporary.overwriteTargetFileWithTemporary())
        return juce::Result::fail("Could not replace the MIDI file. The previous file is kept.");
    return juce::Result::ok();
}
namespace
{
// Written on a preset's channels and sends in place of channel IDs that only mean something in the
// document they came from; removed again on load.
const juce::Identifier presetKindID { "kind" }, presetCountID { "count" }, presetVersion { "version" },
    presetRacksID { "RACKS" }, presetFoldersID { "FOLDERS" },
    outputNameID { "composerPresetOutputName" }, outputRoleID { "composerPresetOutputRole" },
    sendTrackID { "composerPresetSendTrack" }, sendNameID { "composerPresetSendName" }, sendRoleID { "composerPresetSendRole" };

void forEachPluginState(juce::ValueTree tree, const std::function<void(juce::ValueTree)>& visit)
{
    if (tree.hasType(te::IDs::PLUGIN)) visit(tree);
    for (auto child : tree) forEachPluginState(child, visit);
}
}

// ---- D94: track presets --------------------------------------------------------------------------
juce::String ProjectSession::trackPresetCaption(const juce::String& kind, int count)
{
    if (kind == "folder") return juce::String::fromUTF8("Folder · ") + juce::String(count);
    if (kind == "busfolder") return juce::String::fromUTF8("Bus · ") + juce::String(count);
    if (kind == "fx") return "FX";
    if (kind == "bus") return "Bus";
    return "Track";
}

juce::ValueTree ProjectSession::trackPreset(const juce::ValueTree& identity, const juce::String& folderRequest) const
{
    if (edit == nullptr) return {};
    auto folderID = folderRequest;
    auto* single = folderID.isEmpty() ? resolveTrack(identity) : nullptr;
    if (folderID.isEmpty())
    {
        if (single == nullptr || trackRole::read(single->state) == TrackRole::master) return {};
        // A bus folder's bus stands for its folder.
        for (const auto& info : folders()) if (info.bus == single->state) folderID = info.id;
    }
    std::vector<te::AudioTrack*> members;
    std::vector<juce::ValueTree> definitions;
    int count = 1;
    juce::String kind = single != nullptr ? juce::String(trackRole::toString(trackRole::read(single->state))) : juce::String();
    if (kind == trackRole::hybridValue) kind = "track";
    if (folderID.isNotEmpty())
    {
        const auto info = folder(folderID);
        if (info.id.isEmpty()) return {};
        std::function<void(const juce::String&)> gather = [&](const juce::String& id)
        {
            auto definition = findFolderTree(id).createCopy();
            if (id == folderID) definition.removeProperty(trackFolder::parent, nullptr);
            definition.removeProperty(trackFolder::pinnedTop, nullptr);
            definitions.push_back(definition);
            for (const auto& child : childFolders(id)) gather(child);
        };
        gather(folderID);
        const auto deep = folderTracksDeep(folderID);
        for (auto* track : channelTracks(*edit))
            if (track->state == info.bus || std::find(deep.begin(), deep.end(), track->state) != deep.end()) members.push_back(track);
        count = static_cast<int>(deep.size());
        kind = info.hasBus() ? "busfolder" : "folder";
    }
    else members.push_back(single);
    juce::StringArray inside;
    for (auto* track : members) inside.add(track->itemID.toString());
    // The kind and count come first, so a listing reads only the file's head.
    juce::ValueTree preset(trackPresetType);
    preset.setProperty(presetKindID, kind, nullptr);
    preset.setProperty(presetCountID, count, nullptr);
    preset.setProperty(presetVersion, 1, nullptr);
    juce::ValueTree racks(presetRacksID);
    const auto buses = fxBuses();
    for (auto* track : members)
    {
        for (auto* plugin : track->pluginList) plugin->flushPluginStateToValueTree();
        track->flushStateToValueTree();
        auto copy = track->state.createCopy();
        for (int i = copy.getNumChildren(); --i >= 0;)
            if (te::Clip::isClipState(copy.getChild(i))) copy.removeChild(i, nullptr);
        for (const auto& property : { te::IDs::mute, te::IDs::solo, te::IDs::soloIsolate,
                                      juce::Identifier("composerMonitor"), juce::Identifier("composerMonitorMode"), juce::Identifier("composerAudioMonitor"),
                                      trackFolder::trackPinnedTop, trackFolder::trackHidden })
            copy.removeProperty(property, nullptr);
        if (folderID.isEmpty()) copy.removeProperty(trackFolder::trackProperty, nullptr);
        copy.removeProperty(outputTrack::property, nullptr);
        if (auto* destination = track->getOutput().getDestinationTrack())
        {
            if (inside.contains(destination->itemID.toString())) copy.setProperty(outputTrack::property, destination->itemID.toString(), nullptr);
            else
            {
                copy.setProperty(outputNameID, destination->getName(), nullptr);
                copy.setProperty(outputRoleID, trackRole::toString(trackRole::read(destination->state)), nullptr);
            }
        }
        for (int i = copy.getNumChildren(); --i >= 0;)
        {
            auto child = copy.getChild(i);
            if (!child.hasType(te::IDs::PLUGIN) || child[te::IDs::type].toString() != te::AuxSendPlugin::xmlTypeName) continue;
            // D58 sidechain feeds belong to the plugin they feed, which stays in this document.
            if (sidechain::tagged(child)) { copy.removeChild(i, nullptr); continue; }
            const int bus = child[te::IDs::busNum];
            const auto found = std::find_if(buses.begin(), buses.end(), [&](const FxBus& entry) { return entry.bus == bus; });
            auto* destination = found != buses.end() ? resolveTrack(found->track) : nullptr;
            if (destination == nullptr) { copy.removeChild(i, nullptr); continue; }
            if (inside.contains(destination->itemID.toString())) child.setProperty(sendTrackID, destination->itemID.toString(), nullptr);
            else
            {
                child.setProperty(sendNameID, destination->getName(), nullptr);
                child.setProperty(sendRoleID, trackRole::toString(trackRole::read(destination->state)), nullptr);
            }
        }
        forEachPluginState(copy, [&](juce::ValueTree plugin)
        {
            plugin.removeProperty(te::IDs::sidechainSourceID, nullptr);
            if (plugin[te::IDs::type].toString() != te::RackInstance::xmlTypeName) return;
            const auto rackID = te::EditItemID::fromProperty(plugin, te::IDs::rackType);
            if (auto type = edit->getRackList().getRackTypeForID(rackID); type != nullptr && !racks.getChildWithProperty(te::IDs::id, rackID.toString()).isValid())
            {
                type->flushStateToValueTree();
                racks.appendChild(type->state.createCopy(), nullptr);
            }
        });
        preset.appendChild(copy, nullptr);
    }
    forEachPluginState(racks, [](juce::ValueTree plugin) { plugin.removeProperty(te::IDs::sidechainSourceID, nullptr); });
    preset.appendChild(racks, nullptr);
    if (!definitions.empty())
    {
        juce::ValueTree list(presetFoldersID);
        for (auto& definition : definitions) list.appendChild(definition, nullptr);
        preset.appendChild(list, nullptr);
    }
    return preset;
}

juce::Result ProjectSession::loadTrackPreset(const juce::ValueTree& preset, int beforeTrackIndex, const juce::String& folderID,
                                             juce::StringArray* missing, std::vector<juce::ValueTree>* created, bool ownStep)
{
    if (edit == nullptr) return juce::Result::fail("No document is open.");
    if (!preset.hasType(trackPresetType) || !preset.getChildWithName(te::IDs::TRACK).isValid())
        return juce::Result::fail("This file is not a track preset.");
    if (folderID.isNotEmpty() && folder(folderID).id.isEmpty()) return juce::Result::fail("Folder no longer exists.");
    if (auto result = articulation::validate(preset, preset); result.failed()) return result;
    if (auto result = directions::validateImport(preset, edit->tempoSequence); result.failed()) return result;
    stop();
    auto& history = edit->getUndoManager();
    if (ownStep) history.beginNewTransaction("Load track preset");
    // Channels and racks are remapped together, so a rack instance keeps its rack and an internal route
    // its channel. Folder IDs are Composer's own ("F3"), so folders are renumbered separately below.
    juce::ValueTree work("PRESET");
    for (const auto& child : preset)
        if (child.hasType(te::IDs::TRACK) || child.hasType(presetRacksID)) work.appendChild(child.createCopy(), nullptr);
    te::EditItemID::IDMap map;
    te::EditItemID::remapIDs(work, nullptr, *edit, &map);
    remapRackReferences(work, map);
    directions::remap(work, map);
    const auto mapped = [&map](const juce::String& id)
    {
        const auto found = map.find(te::EditItemID::fromString(id));
        return found != map.end() ? found->second.toString() : juce::String();
    };
    for (auto track : work)
    {
        if (!track.hasType(te::IDs::TRACK)) continue;
        if (track.hasProperty(outputTrack::property)) track.setProperty(outputTrack::property, mapped(track[outputTrack::property].toString()), nullptr);
        for (auto plugin : track)
            if (plugin.hasProperty(sendTrackID)) plugin.setProperty(sendTrackID, mapped(plugin[sendTrackID].toString()), nullptr);
    }
    std::map<juce::String, juce::String> folderMap;
    std::vector<juce::ValueTree> addedFolders;
    for (const auto& definition : preset.getChildWithName(presetFoldersID))
    {
        auto copy = definition.createCopy();
        folderMap[copy[trackFolder::id].toString()] = nextFolderId();
        copy.setProperty(trackFolder::id, folderMap[copy[trackFolder::id].toString()], nullptr);
        folderList(true).appendChild(copy, &history);
        addedFolders.push_back(copy);
    }
    for (auto& definition : addedFolders)
    {
        const auto parent = definition[trackFolder::parent].toString();
        if (folderMap.count(parent)) definition.setProperty(trackFolder::parent, folderMap[parent], &history);
        else if (folderID.isNotEmpty()) definition.setProperty(trackFolder::parent, folderID, &history);
        else definition.removeProperty(trackFolder::parent, &history);
        if (definition.hasProperty(trackFolder::bus)) definition.setProperty(trackFolder::bus, mapped(definition[trackFolder::bus].toString()), &history);
        for (auto route : definition.getChildWithName(trackFolder::routes))
        {
            route.setProperty(trackFolder::routeTrack, mapped(route[trackFolder::routeTrack].toString()), &history);
            const auto output = route[trackFolder::routeOutput].toString();
            if (output.startsWith(trackFolder::savedTrackPrefix) && mapped(output.fromFirstOccurrenceOf(trackFolder::savedTrackPrefix, false, false)).isNotEmpty())
                route.setProperty(trackFolder::routeOutput, trackFolder::savedTrackPrefix + mapped(output.fromFirstOccurrenceOf(trackFolder::savedTrackPrefix, false, false)), &history);
        }
    }
    for (auto rack : work.getChildWithName(presetRacksID).createCopy()) edit->getRackList().addRackTypeFrom(rack);

    // Where the channels go: before the channel at the index (never after the master); a lone FX or bus
    // joins the pinned block, before the master, as a new one would.
    const auto all = channelTracks(*edit);
    int masterIndex = all.size();
    for (int i = 0; i < all.size(); ++i) if (trackRole::read(all[i]->state) == TrackRole::master) masterIndex = i;
    const auto kind = preset[presetKindID].toString();
    const int at = kind == "fx" || kind == "bus" ? masterIndex : juce::jlimit(0, masterIndex, beforeTrackIndex);
    juce::ValueTree preceding;
    if (at < all.size()) preceding = edit->state.getChild(edit->state.indexOf(all[at]->state) - 1);
    else if (!all.isEmpty()) preceding = all.getLast()->state;
    std::vector<te::AudioTrack*> inserted;
    for (auto state : work)
    {
        if (!state.hasType(te::IDs::TRACK)) continue;
        auto copy = state.createCopy();
        // Every aux return takes a bus number free in this document.
        int bus = -1;
        for (auto plugin : copy)
            if (plugin.hasType(te::IDs::PLUGIN) && plugin[te::IDs::type].toString() == te::AuxReturnPlugin::xmlTypeName)
                plugin.setProperty(te::IDs::busNum, bus = nextFreeAuxBus(*edit), nullptr);
        if (folderMap.count(copy[trackFolder::trackProperty].toString()))
            copy.setProperty(trackFolder::trackProperty, folderMap[copy[trackFolder::trackProperty].toString()], nullptr);
        else if (folderID.isNotEmpty() && trackRole::read(copy) != TrackRole::bus) copy.setProperty(trackFolder::trackProperty, folderID, nullptr);
        else copy.removeProperty(trackFolder::trackProperty, nullptr);
        auto* track = dynamic_cast<te::AudioTrack*>(edit->insertTrack(copy, edit->state, preceding, nullptr).get());
        if (track == nullptr) { history.undoCurrentTransactionOnly(); return juce::Result::fail("The preset's channels could not be created."); }
        if (bus >= 0) edit->setAuxBusName(bus, track->getName());
        preceding = track->state;
        inserted.push_back(track);
    }
    // D100: a preset saved before track kinds follows the open-time rule (its tracks carry no parts).
    assignTrackKinds();
    const auto byID = [&inserted](const juce::String& id) -> te::AudioTrack*
    {
        for (auto* track : inserted) if (track->itemID.toString() == id) return track;
        return nullptr;
    };
    // Routing channels outside the preset are found by name and role.
    const auto outside = [&](const juce::String& name, const juce::String& role) -> te::AudioTrack*
    {
        for (auto* track : channelTracks(*edit))
            if (std::find(inserted.begin(), inserted.end(), track) == inserted.end() && track->getName() == name
                && trackRole::toString(trackRole::read(track->state)) == role) return track;
        return nullptr;
    };
    juce::StringArray lost;
    for (auto* track : inserted)
    {
        std::vector<te::AuxSendPlugin*> sends;
        for (auto* plugin : track->pluginList) if (auto* send = dynamic_cast<te::AuxSendPlugin*>(plugin)) sends.push_back(send);
        for (auto* send : sends)
        {
            auto state = send->state;
            te::AudioTrack* destination = nullptr;
            if (state.hasProperty(sendTrackID)) destination = byID(state[sendTrackID].toString());
            else if (state.hasProperty(sendNameID)) destination = outside(state[sendNameID].toString(), state[sendRoleID].toString());
            auto* ret = destination != nullptr ? findAuxReturn(*destination) : nullptr;
            const auto name = state.hasProperty(sendNameID) ? state[sendNameID].toString() : juce::String("a send");
            for (const auto& property : { sendTrackID, sendNameID, sendRoleID }) state.removeProperty(property, nullptr);
            if (ret == nullptr || (destination != nullptr && routingWouldCycle(*track, *destination)))
            {
                lost.addIfNotAlreadyThere(name);
                send->deleteFromParent();
                continue;
            }
            state.setProperty(te::IDs::busNum, auxBusOf(*ret), nullptr);
        }
        if (auto* destination = track->state.hasProperty(outputTrack::property) ? byID(track->state[outputTrack::property].toString()) : nullptr)
            routeOutputTo(*track, *destination);
        else if (track->state.hasProperty(outputNameID))
        {
            const auto name = track->state[outputNameID].toString();
            const auto role = track->state[outputRoleID].toString();
            auto* target = role == trackRole::masterValue ? nullptr : outside(name, role);
            if (target != nullptr && !routingWouldCycle(*track, *target)) routeOutputTo(*track, *target);
            else
            {
                if (role != trackRole::masterValue) lost.addIfNotAlreadyThere(name);
                routeToMainOutput(*track);
            }
            // Joining a bus folder routes the channel to its bus, as dropping it there would.
            applyFolderRouting(*track, track->state[trackFolder::trackProperty].toString(), {});
        }
        for (const auto& property : { outputNameID, outputRoleID }) track->state.removeProperty(property, nullptr);
    }
    // The preset's own bus sums into the bus of the folder it was dropped in, like a nested bus folder.
    for (auto& definition : addedFolders)
        if (definition[trackFolder::parent].toString() == folderID && folderID.isNotEmpty())
            if (auto* bus = byID(definition[trackFolder::bus].toString())) applyFolderRouting(*bus, folderID, {});
    reconcileRouting();
    pruneSidechains();
    updateMidiInputs();
    updateAudioInputs();
    setActiveTrack(inserted.front()->state);
    if (ownStep) history.beginNewTransaction();
    modified = true;
    if (missing) *missing = lost;
    if (created) for (auto* track : inserted) created->push_back(track->state);
    return juce::Result::ok();
}

// D94: a channel just appended goes before the channel at `beforeTrackIndex` (never after the master), in `folderID`.
void ProjectSession::placeNewChannel(te::AudioTrack& track, int beforeTrackIndex, const juce::String& folderID)
{
    auto& history = edit->getUndoManager();
    const auto all = channelTracks(*edit);
    int masterIndex = all.size();
    for (int i = 0; i < all.size(); ++i) if (trackRole::read(all[i]->state) == TrackRole::master) masterIndex = i;
    const int at = juce::jlimit(0, masterIndex, beforeTrackIndex);
    if (at < all.indexOf(&track))
        edit->state.moveChild(edit->state.indexOf(track.state), edit->state.indexOf(all[at]->state), &history);
    if (folderID.isNotEmpty())
    {
        track.state.setProperty(trackFolder::trackProperty, folderID, &history);
        applyFolderRouting(track, folderID, {});
    }
    reconcileRouting();
}

// D94: a rack template or preset dropped on empty space: a new MIDI track named after it holding the rack.
juce::Result ProjectSession::addTrackWithRack(const juce::ValueTree& preset, const juce::String& name, int beforeTrackIndex,
                                              const juce::String& folderID, juce::String* created)
{
    if (!preset.hasType(rackPresetType) || !preset.getChildWithName(te::IDs::RACK).isValid())
        return juce::Result::fail("This file is not a rack preset.");
    if (folderID.isNotEmpty() && folder(folderID).id.isEmpty()) return juce::Result::fail("Folder no longer exists.");
    if (pendingInstrument && presetIsInstrument(preset)) return juce::Result::fail("An instrument is still loading.");
    stop();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("New track with " + name);
    auto* track = insertChannel(name, TrackRole::hybrid);
    if (track == nullptr) { history.undoCurrentTransactionOnly(); return juce::Result::fail("Unable to create the track."); }
    placeNewChannel(*track, beforeTrackIndex, folderID);
    setActiveTrack(track->state);
    // The rack joins this transaction, so the track and its rack are one undo step.
    const auto loaded = loadRackPreset(track->state, preset, {}, false, created, true);
    if (loaded.failed()) { history.undoCurrentTransactionOnly(); return loaded; }
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::addInstrumentTrack(const juce::PluginDescription& description, int beforeTrackIndex, const juce::String& folderID)
{
    if (!description.isInstrument || (description.pluginFormatName != "VST3" && description.pluginFormatName != "AudioUnit"))
        return juce::Result::fail("Choose a VST3 or Audio Unit instrument.");
    if (pendingInstrument) return juce::Result::fail("An instrument is still loading.");
    if (folderID.isNotEmpty() && folder(folderID).id.isEmpty()) return juce::Result::fail("Folder no longer exists.");
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("New track with " + description.name);
    auto* track = insertChannel(description.name, TrackRole::hybrid);
    if (track == nullptr) { history.undoCurrentTransactionOnly(); return juce::Result::fail("Unable to create the track."); }
    placeNewChannel(*track, beforeTrackIndex, folderID);
    setActiveTrack(track->state);
    history.beginNewTransaction();
    modified = true;
    return loadInstrument(description, { track->state });
}
}
