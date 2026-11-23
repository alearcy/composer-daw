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

namespace te = tracktion;
namespace composer
{
void ensureSidechainInputs(te::RackType&, bool needed); // D59.4, ProjectSessionRacks.cpp
// D59.3a, defined in ProjectSessionRacks.cpp and below: the Plugin slot's instrument rack, and a
// plugin added to a rack with the instrument cables (MIDI In -> it -> Out).
te::RackInstance* instrumentRackOf(te::AudioTrack&);
bool addToInstrumentRack(te::RackType&, te::Plugin&, juce::Point<float> at = { -1.0f, -1.0f });
te::RackType::Ptr createRackType(te::Edit&, const juce::String& name, bool transparent, int macros);
void removeRack(te::Edit&, te::RackInstance&);
juce::ValueTree remappedRackTree(te::Edit&, const juce::ValueTree& presetRack); // D59.5
void remapRackReferences(juce::ValueTree, const te::EditItemID::IDMap&); // D59.5, D94
// D45: marker lane list on the edit root and the composer properties on each MarkerClip.
namespace
{
const juce::Identifier markerLaneList ("COMPOSERMARKERLANES"), markerLaneItem ("LANE"),
    markerLaneId ("id"), markerLaneName ("name"), markerLaneHeightId ("height"), markerLaneCollapsedId ("collapsed"),
    markerLane ("composerLane"), markerPoint ("composerPoint"), markerColour ("composerColour");
}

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

juce::String midiRoute(te::AudioTrack& track)
{
    if (auto* device = dynamic_cast<te::MidiOutputDevice*>(track.getOutput().getOutputDevice(false)))
        return device->getDeviceID();
    const auto id = track.getOutput().getOutputDeviceID();
    // Tracktion's native MIDI output IDs retain their type even while the device is absent.
    return id.startsWith("midiout_") ? id : juce::String();
}

bool exclusiveMidiRoute(te::AudioTrack& track, const juce::Array<te::AudioTrack*>& tracks)
{
    const auto id = midiRoute(track);
    if (id.isEmpty()) return true;
    return std::none_of(tracks.begin(), tracks.end(), [&](auto* other) { return other != &track && midiRoute(*other) == id; });
}

bool allMidiInputs(const te::InputDevice& device)
{
    const auto* virtualInput = dynamic_cast<const te::VirtualMidiInputDevice*>(&device);
    return virtualInput && virtualInput->useAllInputs;
}
bool selectableMidiInput(const te::InputDevice& device)
{
    return device.getDeviceType() == te::InputDevice::physicalMidiDevice || allMidiInputs(device);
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

// The trim stage is identified by its plugin type, never by chain position.
inputTrim::InputTrimPlugin* findInputTrim(te::AudioTrack& track)
{
    for (auto* plugin : track.pluginList)
        if (auto* trim = dynamic_cast<inputTrim::InputTrimPlugin*>(plugin))
            return trim;
    return nullptr;
}

int inputTrimIndex(te::AudioTrack& track);

stereoWidth::StereoWidthPlugin* findWidthStage(te::AudioTrack& track)
{
    for (auto* plugin : track.pluginList)
        if (auto* stage = dynamic_cast<stereoWidth::StereoWidthPlugin*>(plugin))
            return stage;
    return nullptr;
}

// Width follows the trim, so the chain stays: input, trim, width, inserts, pan/fader, meter.
int widthStageIndex(te::AudioTrack& track)
{
    int index = 0;
    for (auto* plugin : track.pluginList)
    {
        if (dynamic_cast<inputTrim::InputTrimPlugin*>(plugin) != nullptr) return index + 1;
        ++index;
    }
    return inputTrimIndex(track);
}

// Trim precedes the instrument and the inserts. An FX return's input is the aux-bus sum, which
// the Aux Return plugin adds, so the trim stage must sit after it to colour that signal too.
int inputTrimIndex(te::AudioTrack& track)
{
    int index = 0;
    for (auto* plugin : track.pluginList)
    {
        if (dynamic_cast<te::AuxReturnPlugin*>(plugin) != nullptr) return index + 1;
        ++index;
    }
    return 0;
}

// The master monitoring stage is identified by its plugin type, never by chain position.
masterMono::MasterMonoPlugin* findMasterMono(te::AudioTrack& track)
{
    for (auto* plugin : track.pluginList)
        if (auto* stage = dynamic_cast<masterMono::MasterMonoPlugin*>(plugin))
            return stage;
    return nullptr;
}

// The mono fold follows the fader and precedes the meter, so the meter reads what is heard.
// -1 appends after every other plugin when no meter exists yet.
int masterMonoIndex(te::AudioTrack& track)
{
    int index = 0;
    for (auto* plugin : track.pluginList)
    {
        if (dynamic_cast<te::LevelMeterPlugin*>(plugin) != nullptr) return index;
        ++index;
    }
    return -1;
}

// Aux Return has no factory or accessor; its bus number is the persisted cached value.
juce::ValueTree createPluginState(const char* xmlTypeName, int bus)
{
    auto state = te::createValueTree(te::IDs::PLUGIN, te::IDs::type, xmlTypeName);
    state.setProperty(te::IDs::busNum, bus, nullptr);
    return state;
}

int auxBusOf(te::AuxReturnPlugin& ret) { return ret.busNumber.get(); }

// Index of a plugin in the serial chain; -1 when it is not part of this track.
int pluginChildIndex(te::PluginList& list, te::Plugin& plugin)
{
    for (int i = 0; i < list.state.getNumChildren(); ++i)
        if (list.state.getChild(i) == plugin.state)
            return i;
    return -1;
}

// PluginList::insertPlugin() numbers the chain by plugin, while ValueTree::moveChild() numbers
// the list state children (which also hold MODIFIERS, OUTPUTDEVICES and CLIPSLOTS). Mixing the
// two silently appends a plugin after the meter instead of before the fader.
int pluginListIndex(te::PluginList& list, te::Plugin& plugin)
{
    int index = 0;
    for (auto* candidate : list)
    {
        if (candidate == &plugin) return index;
        ++index;
    }
    return -1;
}

int faderIndex(te::AudioTrack& track)
{
    auto* fader = track.getVolumePlugin();
    return fader != nullptr ? pluginChildIndex(track.pluginList, *fader) : -1;
}

int faderPluginIndex(te::AudioTrack& track)
{
    auto* fader = track.getVolumePlugin();
    return fader != nullptr ? pluginListIndex(track.pluginList, *fader) : -1;
}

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

// Track gain and pan are automatable plugin parameters outside the Edit undo history,
// so the shared channel-strip setters record their own reversible action.
class FaderAction : public juce::UndoableAction
{
public:
    enum class Mode { gain, pan };
    FaderAction(te::VolumeAndPanPlugin::Ptr plugin, Mode mode, double before, double after)
        : fader(std::move(plugin)), parameter(mode), previous(before), next(after) {}
    bool perform() override { return apply(next); }
    bool undo() override { return apply(previous); }
    int getSizeInUnits() override { return 32; }
private:
    bool apply(double value)
    {
        if (fader == nullptr) return false;
        if (parameter == Mode::gain) fader->setVolumeDb(static_cast<float>(value));
        else fader->setPan(static_cast<float>(value));
        return true;
    }
    te::VolumeAndPanPlugin::Ptr fader;
    Mode parameter;
    double previous = 0, next = 0;
};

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
}

struct ProjectSession::LiveInputFeedback : te::PhysicalMidiInputDevice::Listener
{
    // MIDI thread writes, message thread reads: plain counters, no allocation, no locking.
    std::array<std::atomic<int>, 128> held {};
    void handleIncomingMidiMessage (const juce::MidiMessage& message) override
    {
        if (message.isNoteOn())
        {
            const auto pitch = message.getNoteNumber();
            if (pitch >= 0 && pitch < 128) held[(size_t) pitch].fetch_add (1);
        }
        else if (message.isNoteOff())
        {
            const auto pitch = message.getNoteNumber();
            if (pitch >= 0 && pitch < 128 && held[(size_t) pitch].load() > 0)
                held[(size_t) pitch].fetch_sub (1);
        }
        else if (message.isAllNotesOff() || message.isAllSoundOff())
        {
            clear();
        }
    }
    void clear() { for (auto& count : held) count.store (0); }
};

void ProjectSession::syncLiveInputFeedback()
{
    syncChordInput();
    if (!liveFeedback) liveFeedback = std::make_unique<LiveInputFeedback>();
    // Only a monitored or recording track is audible, so only then does a key light up.
    const auto target = isRecording() ? recordingTrack : juce::ValueTree {};
    const auto inputID = (isRecording() || monitoring (target)) ? midiInputID (target) : juce::String();

    std::vector<te::PhysicalMidiInputDevice*> available;
    juce::String anyID;
    const auto devices = engine->getDeviceManager().getMidiInDevices();
    for (const auto& device : devices)
        if (allMidiInputs (*device)) anyID = device->getDeviceID();
        else if (auto* physical = dynamic_cast<te::PhysicalMidiInputDevice*> (device.get()))
            available.push_back (physical);

    std::vector<te::PhysicalMidiInputDevice*> wanted;
    if (inputID.isNotEmpty())
        for (auto* device : available)
            if (inputID == anyID || device->getDeviceID() == inputID) wanted.push_back (device);

    // A vanished device must never be touched again: only current device objects are detached.
    std::erase_if (liveFeedbackDevices, [&] (auto* device)
    {
        if (std::find (available.begin(), available.end(), device) == available.end()) return true;
        if (std::find (wanted.begin(), wanted.end(), device) != wanted.end()) return false;
        device->removeListener (liveFeedback.get());
        return true;
    });
    for (auto* device : wanted)
        if (std::find (liveFeedbackDevices.begin(), liveFeedbackDevices.end(), device) == liveFeedbackDevices.end())
        {
            device->addListener (liveFeedback.get());
            liveFeedbackDevices.push_back (device);
        }
    if (inputID != liveFeedbackInput)
    {
        liveFeedbackInput = inputID;
        liveFeedback->clear();
    }
}

// ---- D103: step input listening ------------------------------------------------------------------
struct ProjectSession::StepListener : te::PhysicalMidiInputDevice::Listener
{
    // MIDI thread: push only (no allocation, no locking, no GUI work).
    void handleIncomingMidiMessage (const juce::MidiMessage& message) override
    {
        if (message.isNoteOn())
            queue.push ({ true, message.getNoteNumber(), message.getVelocity() });
        else if (message.isNoteOff())
            queue.push ({ false, message.getNoteNumber(), 0 });
    }
    step::Queue queue;
};

juce::Result ProjectSession::startStepListening()
{
    if (!edit || !clip) return juce::Result::fail ("Select a MIDI part before step input.");
    auto* track = dynamic_cast<te::AudioTrack*> (clip->getTrack());
    const auto id = track ? midiInputID (track->state) : juce::String();
    if (id.isEmpty()) return juce::Result::fail ("Choose a MIDI input for the track before step input.");
    stopStepListening();
    stepInputID = id;
    stepListeningOn = true;
    syncStepListeners();
    return juce::Result::ok();
}

void ProjectSession::syncStepListeners()
{
    std::vector<te::PhysicalMidiInputDevice*> available;
    juce::String anyID;
    for (const auto& device : engine->getDeviceManager().getMidiInDevices())
        if (allMidiInputs (*device)) anyID = device->getDeviceID();
        else if (auto* physical = dynamic_cast<te::PhysicalMidiInputDevice*> (device.get()))
            available.push_back (physical);
    // A vanished device is never touched again; its listener is retired, not destroyed.
    std::erase_if (stepListeners, [&] (auto& entry)
    {
        if (std::find (available.begin(), available.end(), entry.first) != available.end()) return false;
        retiredStepListeners.push_back (std::move (entry.second));
        return true;
    });
    if (!stepListeningOn) return;
    for (auto* device : available)
        if (stepInputID == anyID || device->getDeviceID() == stepInputID)
            if (std::none_of (stepListeners.begin(), stepListeners.end(), [device] (const auto& e) { return e.first == device; }))
            {
                auto listener = std::make_unique<StepListener>();
                device->addListener (listener.get());
                stepListeners.emplace_back (device, std::move (listener));
            }
}

void ProjectSession::stopStepListening()
{
    stepListeningOn = false;
    if ((stepListeners.empty() && retiredStepListeners.empty()) || !engine) return;
    std::vector<te::PhysicalMidiInputDevice*> available;
    for (const auto& device : engine->getDeviceManager().getMidiInDevices())
        if (auto* physical = dynamic_cast<te::PhysicalMidiInputDevice*> (device.get())) available.push_back (physical);
    for (auto& [device, listener] : stepListeners)
        if (std::find (available.begin(), available.end(), device) != available.end()) device->removeListener (listener.get());
        else retiredStepListeners.push_back (std::move (listener));
    stepListeners.clear();
    // A device that came back as the same object may still hold a retired listener: unhook it from every
    // live device (removing an absent listener is harmless).
    for (auto* device : available)
        for (auto& retired : retiredStepListeners) device->removeListener (retired.get());
}

std::vector<step::Event> ProjectSession::takeStepEvents (bool& missed)
{
    missed = false;
    std::vector<step::Event> events;
    if (!stepListeningOn) return events;
    syncStepListeners();
    for (auto& [device, listener] : stepListeners)
    {
        bool lost = false;
        auto more = listener->queue.pop (lost);
        missed |= lost;
        events.insert (events.end(), more.begin(), more.end());
    }
    return events;
}

juce::String ProjectSession::stepInputSettings() const
{
    return engine->getPropertyStorage().getPropertiesFile().getValue ("stepInput");
}

void ProjectSession::setStepInputSettings (const juce::String& text)
{
    auto& properties = engine->getPropertyStorage().getPropertiesFile();
    if (properties.getValue ("stepInput") == text) return;
    properties.setValue ("stepInput", text);
    properties.saveIfNeeded();
}

void ProjectSession::detachLiveInputFeedback()
{
    detachChordInput();
    if (!liveFeedback) return;
    const auto devices = engine->getDeviceManager().getMidiInDevices();
    for (const auto& device : devices)
        if (auto* physical = dynamic_cast<te::PhysicalMidiInputDevice*> (device.get()))
            if (std::find (liveFeedbackDevices.begin(), liveFeedbackDevices.end(), physical) != liveFeedbackDevices.end())
                physical->removeListener (liveFeedback.get());
    liveFeedbackDevices.clear();
}

std::array<bool, 128> ProjectSession::liveSoundingPitches() const
{
    std::array<bool, 128> result {};
    if (!liveFeedback) return result;
    for (size_t pitch = 0; pitch < result.size(); ++pitch)
        result[pitch] = liveFeedback->held[pitch].load (std::memory_order_relaxed) > 0;
    return result;
}

std::array<bool, 128> ProjectSession::auditionedPitches() const
{
    return auditioned;
}

// D40: the only message this surface takes from its device is the learned trigger (and its note-off),
// so nothing else is diverted from monitoring or recording.
struct ProjectSession::TapSurface : te::ControlSurface
{
    TapSurface(te::ExternalControllerManager& manager, ProjectSession& owner) : te::ControlSurface(manager), session(owner)
    {
        deviceDescription = "Composer Tap Tempo";
        needsMidiChannel = true;
        needsMidiBackChannel = false;
    }
    // Called on the MIDI thread.
    bool wantsMessage(int, const juce::MidiMessage& m) override { return session.tapTriggerWants(m); }
    bool eatsAllMessages() override { return false; }
    // Delivered on the message thread by Tracktion's ExternalController.
    void acceptMidiMessage(int, const juce::MidiMessage& m) override { session.receiveTapMidi(m); }
    ProjectSession& session;
    // Packed trigger for the MIDI thread: controller << 11 | (channel - 1) << 7 | number, or -1.
    std::atomic<int> packed { -1 };
};

// Learning listens to every physical input without consuming anything.
struct ProjectSession::TapLearn : juce::AsyncUpdater
{
    struct Ear : te::PhysicalMidiInputDevice::Listener
    {
        Ear(TapLearn& o, te::PhysicalMidiInputDevice& d) : owner(o), device(&d), name(d.getName()) {}
        void handleIncomingMidiMessage(const juce::MidiMessage& m) override
        {
            if (!m.isNoteOn() && !m.isController()) return;
            const juce::SpinLock::ScopedLockType lock(owner.lock);
            if (owner.heard) return;
            owner.heard = tap::Trigger { name, m.getChannel(), m.isController() ? m.getControllerNumber() : m.getNoteNumber(),
                                         m.isController() };
            owner.triggerAsyncUpdate();
        }
        TapLearn& owner;
        te::PhysicalMidiInputDevice* device;
        juce::String name;
    };
    explicit TapLearn(ProjectSession& s) : session(s) {}
    ~TapLearn() override { cancelPendingUpdate(); stop(); }
    void start()
    {
        stop();
        heard.reset();
        for (const auto& device : session.engine->getDeviceManager().getMidiInDevices())
            if (auto* physical = dynamic_cast<te::PhysicalMidiInputDevice*>(device.get()))
            {
                ears.push_back(std::make_unique<Ear>(*this, *physical));
                physical->addListener(ears.back().get());
            }
    }
    void stop()
    {
        // A vanished device must never be touched again: only current device objects are detached.
        for (const auto& device : session.engine->getDeviceManager().getMidiInDevices())
            for (const auto& ear : ears)
                if (ear->device == device.get()) ear->device->removeListener(ear.get());
        ears.clear();
    }
    void handleAsyncUpdate() override
    {
        std::optional<tap::Trigger> learned;
        { const juce::SpinLock::ScopedLockType lock(this->lock); learned = heard; }
        if (!learned || ears.empty()) return;
        stop();
        session.setTapTrigger(learned);
        if (session.onTapTriggerLearned) session.onTapTriggerLearned();
    }
    ProjectSession& session;
    std::vector<std::unique_ptr<Ear>> ears;
    juce::SpinLock lock;
    std::optional<tap::Trigger> heard;
};

void ProjectSession::setTapTrigger(std::optional<tap::Trigger> trigger)
{
    tapTriggerState = std::move(trigger);
    tapControllerValue = 0;
    engine->getPropertyStorage().getPropertiesFile().setValue("tapTempoMidiTrigger",
        tapTriggerState ? tapTriggerState->toString() : juce::String());
    if (!tapSurface || !tapController) return;
    tapSurface->packed = tapTriggerState
        ? (tapTriggerState->controller ? 1 << 11 : 0) | (tapTriggerState->channel - 1) << 7 | tapTriggerState->number : -1;
    // Tracktion binds the controller to its input by device name and attaches it when the device appears.
    tapController->setMidiInputDevice(0, tapTriggerState ? tapTriggerState->device : juce::String());
}
void ProjectSession::learnTapTrigger(bool start)
{
    if (!tapLearn) tapLearn = std::make_unique<TapLearn>(*this);
    if (start) tapLearn->start(); else tapLearn->stop();
}
bool ProjectSession::learningTapTrigger() const { return tapLearn && !tapLearn->ears.empty(); }
bool ProjectSession::tapTriggerWants(const juce::MidiMessage& m) const
{
    const auto packed = tapSurface ? tapSurface->packed.load() : -1;
    if (packed < 0 || m.getChannel() != ((packed >> 7) & 15) + 1) return false;
    return (packed >> 11) ? m.isController() && m.getControllerNumber() == (packed & 127)
                          : m.isNoteOnOrOff() && m.getNoteNumber() == (packed & 127);
}
void ProjectSession::receiveTapMidi(const juce::MidiMessage& m)
{
    if (!tapTriggerState || !tapTriggerState->matches(m)) return;
    bool taps = m.isNoteOn();
    if (tapTriggerState->controller)
    {
        // A CC taps when it crosses up through 64, like a sustain pedal going down.
        taps = tapControllerValue < 64 && m.getControllerValue() >= 64;
        tapControllerValue = m.getControllerValue();
    }
    if (!taps) return;
    // JUCE stamps incoming MIDI on the same hi-res millisecond clock the keyboard taps use.
    const auto stamp = m.getTimeStamp() > 0 ? m.getTimeStamp() : juce::Time::getMillisecondCounterHiRes() * 0.001;
    tapTempo(stamp);
}

juce::Result ProjectSession::auditionKeyDown(int pitch, int velocity)
{
    if (edit == nullptr || !juce::isPositiveAndBelow(pitch, 128))
        return juce::Result::fail("Select a part before auditioning its keys.");
    auto* targetTrack = resolveTrack(auditionTrack);
    if (targetTrack == nullptr) targetTrack = selectedTrack();
    if (targetTrack == nullptr) return juce::Result::fail("Select a track before auditioning its keys.");
    if (instrumentSlot(targetTrack) == nullptr && midiRoute(*targetTrack).isEmpty())
        return juce::Result::fail("Load an instrument on this track to hear the keys.");
    // The graph has to exist before a live note can travel through it; this is the same allocation
    // Play performs, so a press never waits for a first transport start. A context already allocated
    // by the host (a rendered graph) is used as it is, so auditioning never needs its own device.
    auto& transport = edit->getTransport();
    if (transport.getCurrentPlaybackContext() == nullptr)
    {
        if (const auto result = initialisePlayback(); result.failed()) return result;
        transport.ensureContextAllocated();
    }
    // One key at a time: a glissando releases the previous key before the new one starts, so a press
    // can never leave a note hanging on the instrument.
    auditionKeyUpAll();
    const auto clamped = juce::jlimit(1, 127, velocity);
    targetTrack->injectLiveMidiMessage(juce::MidiMessage::noteOn(1, pitch, (juce::uint8) clamped), auditionSource);
    auditioned[(size_t) pitch] = true;
    auditionTrack = targetTrack->state;
    return juce::Result::ok();
}

void ProjectSession::auditionKeyUp(int pitch)
{
    if (!juce::isPositiveAndBelow(pitch, 128) || !auditioned[(size_t) pitch]) return;
    auditioned[(size_t) pitch] = false;
    if (auto* targetTrack = resolveTrack(auditionTrack))
        targetTrack->injectLiveMidiMessage(juce::MidiMessage::noteOff(1, pitch), auditionSource);
}

void ProjectSession::auditionKeyUpAll()
{
    for (int pitch = 0; pitch < 128; ++pitch) auditionKeyUp(pitch);
    auditionTrack = {};
}

// One message-thread registration on the selected channel's own Tracktion meter. The meter sums
// post-fader on the audio thread; this client only reads and clears the peaks for display.
// The plugin reference keeps the measurer alive until the client is removed, even after its
// track was deleted.
struct ProjectSession::MeterClient
{
    te::LevelMeasurer::Client client;
    te::Plugin::Ptr plugin;
    te::LevelMeasurer* measurer = nullptr;
    juce::ValueTree track;
    int reader = 0;
    ~MeterClient() { if (measurer != nullptr) measurer->removeClient(client); }
};
void ProjectSession::resetMeterClient()
{
    meterClients.clear();
}
ProjectSession::MeterReading ProjectSession::trackMeter(const juce::ValueTree& identity, int reader)
{
    MeterReading reading;
    auto found = std::find_if(meterClients.begin(), meterClients.end(),
        [&](const auto& c) { return c->track == identity && c->reader == reader; });
    // Polled per strip at 25 Hz: a client whose plugin is still this live channel's first level
    // meter is kept without resolving the track, which walks every channel.
    const auto stillFirstMeter = [&]
    {
        const auto& meterState = (*found)->plugin->state;
        if (edit == nullptr || !identity.isValid() || sidechain::tagged(identity) || !identity.isAChildOf(edit->state)
            || meterState.getParent() != identity) return false;
        for (const auto& child : identity)
            if (child == meterState) return true;
            else if (child.hasType(te::IDs::PLUGIN) && child[te::IDs::type].toString() == te::LevelMeterPlugin::xmlTypeName) return false;
        return false;
    };
    if (found == meterClients.end() || !stillFirstMeter())
    {
        auto* track = resolveTrack(identity);
        auto* meter = edit == nullptr || track == nullptr ? nullptr : track->pluginList.findFirstPluginOfType<te::LevelMeterPlugin>();
        if (found != meterClients.end() && (meter == nullptr || (*found)->measurer != &meter->measurer))
            meterClients.erase(found);
        if (meter == nullptr) return reading;
        found = std::find_if(meterClients.begin(), meterClients.end(),
            [&](const auto& c) { return c->track == identity && c->reader == reader; });
        if (found == meterClients.end())
        {
            auto created = std::make_unique<MeterClient>();
            created->plugin = meter;
            created->measurer = &meter->measurer;
            created->track = identity;
            created->reader = reader;
            meter->measurer.addClient(created->client);
            meterClients.push_back(std::move(created));
            found = std::prev(meterClients.end());
        }
    }
    auto& client = (*found)->client;
    reading.leftDb = client.getAndClearAudioLevel(0).dB;
    reading.rightDb = client.getAndClearAudioLevel(1).dB;
    // Tracktion's getAndClearOverload reports a pending clear request, not an overload: a peak at
    // or above full scale is the clip.
    reading.clipped = std::max(reading.leftDb, reading.rightDb) >= 0.0;
    return reading;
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
juce::Result ProjectSession::selectAllAudioChannels(bool inputs)
{
    if (isRecording()) return juce::Result::fail("Stop MIDI recording before changing enabled audio channels.");
    const bool wasClean = !isModified();
    stop();
    auto& manager = engine->getDeviceManager().deviceManager;
    auto* device = manager.getCurrentAudioDevice();
    if (!device || !device->isOpen()) return juce::Result::fail("Open Audio settings and select an available interface first.");
    const auto count = inputs ? device->getInputChannelNames().size() : device->getOutputChannelNames().size();
    if (count == 0) return juce::Result::fail(inputs ? "This interface has no audio inputs." : "This interface has no audio outputs.");
    auto setup = manager.getAudioDeviceSetup();
    if ((inputs ? setup.inputDeviceName : setup.outputDeviceName).isEmpty())
        return juce::Result::fail(inputs ? "Select an input device in Audio settings first." : "Select an output device in Audio settings first.");
    auto& channels = inputs ? setup.inputChannels : setup.outputChannels;
    channels.clear(); channels.setRange(0, count, true);
    if (inputs) setup.useDefaultInputChannels = false;
    else setup.useDefaultOutputChannels = false;
    const auto error = manager.setAudioDeviceSetup(setup, true);
    audioInputCacheDirty = true;
    updateMidiInputs();
    if (wasClean) edit->resetChangedStatus();
    return error.isEmpty() ? juce::Result::ok() : juce::Result::fail(error);
}
std::vector<juce::MidiDeviceInfo> ProjectSession::audioInputs() const
{
    auto& devices = engine->getDeviceManager();
    auto& manager = devices.deviceManager;
    // The hosted device is an in-process software fixture, not a microphone.
    if (manager.getCurrentAudioDeviceType() != "Hosted Device" && !audioInputPermissionGranted()) return {};
    auto* hardware = manager.getCurrentAudioDevice();
    auto inputs = devices.getWaveInputDevices();
    const auto fingerprint = [&]
    {
        auto value = manager.getCurrentAudioDeviceType() + "\n" + manager.getAudioDeviceSetup().inputDeviceName;
        if (hardware && hardware->isOpen()) value += "\n" + hardware->getActiveInputChannels().toString(16);
        for (auto* input : inputs)
        {
            value += "\n" + input->getDeviceID() + (input->isEnabled() ? ":1" : ":0");
            for (const auto& channel : input->getChannels()) value += ":" + juce::String(channel.indexInDevice);
        }
        return value;
    };
    const auto current = fingerprint();
    if (!audioInputCacheDirty && hardware == audioInputCacheDevice && current == audioInputCacheFingerprint)
        return cachedAudioInputs;

    const AudioInputSnapshot snapshot(manager);
    // JUCE enables individual physical channels, while Tracktion may still group
    // them as stereo. Split partially enabled pairs so e.g. inputs 2 and 10 are
    // selectable without opening their disabled neighbours or enabling monitoring.
    for (;;)
    {
        auto partial = std::find_if(inputs.begin(), inputs.end(), [&](auto* input)
        {
            if (!input->isEnabled() || input->getChannels().size() != 2) return false;
            int active = 0;
            for (const auto& channel : input->getChannels()) if (snapshot.active[channel.indexInDevice]) ++active;
            return active == 1;
        });
        if (partial == inputs.end()) break;
        devices.setDeviceNumChannels(**partial, 1);
        devices.dispatchPendingUpdates();
        inputs = devices.getWaveInputDevices();
    }
    cachedAudioInputs.clear(); cachedAudioInputKeys.clear();
    for (auto* input : inputs)
        if (const auto key = audioInputKey(*input, snapshot); key.isNotEmpty())
        {
            cachedAudioInputs.push_back({(input->getChannels().size() == 1 ? "Mono: " : "Stereo: ") + input->getAliasOrName()
                + " (" + snapshot.deviceName + ")", key});
            cachedAudioInputKeys.emplace_back(input->getDeviceID(), key);
        }
    audioInputCacheDevice = hardware;
    audioInputCacheFingerprint = fingerprint();
    audioInputCacheDirty = false;
    return cachedAudioInputs;
}
juce::String ProjectSession::audioInputID(const juce::ValueTree& target) const
{
    auto* track = resolveTrack(target);
    return track ? track->state["composerAudioInput"].toString() : juce::String();
}
juce::String ProjectSession::audioInputName(const juce::ValueTree& target) const
{
    const auto id = audioInputID(target);
    if (id.isEmpty()) return "None";
    for (const auto& input : audioInputs()) if (input.identifier == id) return input.name;
    auto* track = resolveTrack(target);
    return "Unavailable: " + (track ? track->state["composerAudioInputName"].toString() : id);
}
bool ProjectSession::audioMonitoring(const juce::ValueTree& target) const
{
    auto* track = resolveTrack(target);
    return track && static_cast<bool>(track->state["composerAudioMonitor"]);
}
juce::Result ProjectSession::setAudioInput(const juce::String& id, const juce::ValueTree& target)
{
    auto* track = resolveTrack(target);
    if (!track) return juce::Result::fail("Track no longer exists.");
    if (!trackKind::isAudio(track->state))
        return juce::Result::fail(trackKind::isMidi(track->state) ? trackKind::audioInputRefusal
                                                                 : "Routing channels and the master do not take a physical audio input.");
    if (isRecording()) return juce::Result::fail("Stop MIDI recording before changing audio input.");
    juce::String name;
    if (id.isNotEmpty())
    {
        for (const auto& input : audioInputs()) if (input.identifier == id) name = input.name;
        if (name.isEmpty()) return juce::Result::fail("Audio input unavailable. Enable its channels in Audio settings and check microphone permission.");
    }
    if (id == audioInputID(target)) return juce::Result::ok();
    stop();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Choose track audio input");
    track->state.setProperty("composerAudioInput", id, &history);
    track->state.setProperty("composerAudioInputName", name, &history);
    // Changing source never starts monitoring a different signal without consent.
    track->state.setProperty("composerAudioMonitor", false, &history);
    updateAudioInputs();
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::setAudioMonitoring(bool enabled, const juce::ValueTree& target)
{
    auto* track = resolveTrack(target);
    if (!track) return juce::Result::fail("Track no longer exists.");
    if (enabled && !trackKind::isAudio(track->state))
        return juce::Result::fail(trackKind::isMidi(track->state) ? trackKind::audioInputRefusal
                                                                 : "Routing channels and the master do not take a physical audio input.");
    if (isRecording()) return juce::Result::fail("Stop MIDI recording before changing audio monitoring.");
    if (enabled && trackDisabled(track->state)) return juce::Result::fail("Track is disabled. Enable it to monitor."); // D83
    if (enabled)
    {
        const auto inputs = audioInputs();
        if (std::none_of(inputs.begin(), inputs.end(), [&](const auto& d) { return d.identifier == audioInputID(target); }))
            return juce::Result::fail("Choose an available audio input first. Check Audio settings and microphone permission.");
        if (midiRoute(*track).isNotEmpty()) return juce::Result::fail("Choose an audio output before monitoring audio.");
    }
    if (audioMonitoring(target) == enabled) return juce::Result::ok();
    stop();
    edit->getUndoManager().beginNewTransaction("Change audio input monitoring");
    track->state.setProperty("composerAudioMonitor", enabled, &edit->getUndoManager());
    updateAudioInputs();
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::setAudioInputChannels(const juce::String& id, int channels)
{
    if (isRecording()) return juce::Result::fail("Stop MIDI recording before configuring audio inputs.");
    if (channels != 1 && channels != 2) return juce::Result::fail("Choose mono or stereo.");
    auto& devices = engine->getDeviceManager();
    for (auto* input : devices.getWaveInputDevices())
        if (audioInputKey(*input) == id && id.isNotEmpty())
        {
            if (devices.getPossibleChannelGroupsForDevice(*input, 2).size() < channels)
                return juce::Result::fail("No adjacent input channel is available for this stereo pair.");
            stop();
            devices.setDeviceNumChannels(*input, static_cast<uint32_t>(channels));
            devices.dispatchPendingUpdates();
            audioInputCacheDirty = true;
            updateAudioInputs();
            return juce::Result::ok();
        }
    return juce::Result::fail("Audio input unavailable. Enable its channels in Audio settings.");
}
void ProjectSession::updateAudioInputs()
{
    if (!playbackInitialised) return;
    const bool wasClean = !isModified();
    auto& devices = engine->getDeviceManager();
    devices.deviceManager.dispatchPendingMessages();
    devices.dispatchPendingUpdates();
    edit->getTransport().ensureContextAllocated();
    const auto available = audioInputs();
    // Only audio tracks take physical audio input (D100); a MIDI track keeps an older saved route inactive.
    juce::Array<te::AudioTrack*> tracks;
    for (auto* track : channelTracks(*edit))
        if (trackKind::isAudio(track->state)) tracks.add(track);
    bool routingChanged = false;
    for (auto* input : edit->getAllInputDevices())
    {
        if (input->owner.getDeviceType() != te::InputDevice::waveDevice) continue;
        auto* wave = dynamic_cast<te::WaveInputDevice*>(&input->owner);
        if (!wave) continue;
        const auto cached = std::find_if(cachedAudioInputKeys.begin(), cachedAudioInputKeys.end(),
            [&](const auto& entry) { return entry.first == wave->getDeviceID(); });
        const auto key = cached == cachedAudioInputKeys.end() ? juce::String() : cached->second;
        const bool connected = key.isNotEmpty() && std::any_of(available.begin(), available.end(), [&](const auto& d) { return d.identifier == key; });
        // D106: a track of the running take records its input whether or not it monitors it; the graph
        // hears the input only when it monitors (composer::audioInputMatches).
        const auto takes = [&](te::AudioTrack& track)
        { return std::find(recordingAudioTracks.begin(), recordingAudioTracks.end(), track.state) != recordingAudioTracks.end(); };
        const auto matches = [&](te::AudioTrack& track)
        {
            return trackKind::isAudio(track.state) && track.state["composerAudioInput"].toString() == key
                && (static_cast<bool>(track.state["composerAudioMonitor"]) || takes(track));
        };
        for (auto target : input->getTargets())
        {
            auto* track = dynamic_cast<te::AudioTrack*>(te::findTrackForID(*edit, target));
            if (!connected || !track || !matches(*track))
            { const auto result = input->removeTarget(target, nullptr); routingChanged |= result.wasOk(); }
            else input->setRecordingEnabled(target, takes(*track));
        }
        for (auto* track : tracks)
            if (connected && matches(*track))
            {
                if (!input->getTargets().contains(track->itemID))
                { const auto result = input->setTarget(track->itemID, false, nullptr); routingChanged |= static_cast<bool>(result); }
                input->setRecordingEnabled(track->itemID, takes(*track));
            }
        input->owner.setMonitorMode(te::InputDevice::MonitorMode::on);
    }
    if (routingChanged) edit->restartPlayback();
    edit->dispatchPendingUpdatesSynchronously();
    if (wasClean) edit->resetChangedStatus();
}
std::vector<juce::MidiDeviceInfo> ProjectSession::audioOutputs() const
{
    std::vector<juce::MidiDeviceInfo> result;
    auto& devices = engine->getDeviceManager();
    for (int i = 0; i < devices.getNumWaveOutDevices(); ++i)
        if (auto* device = devices.getWaveOutDevice(i); device && device->isEnabled())
            result.push_back({device->getAliasOrName(), device->getDeviceID()});
    return result;
}
juce::String ProjectSession::audioOutputID(const juce::ValueTree& target) const
{
    auto* track = resolveTrack(target);
    if (!track || track->getOutput().usesDefaultAudioOut()) return {};
    if (auto* device = dynamic_cast<te::WaveOutputDevice*>(track->getOutput().getOutputDevice(false)))
        return device->getDeviceID();
    return track->getOutput().getOutputDeviceID();
}
juce::String ProjectSession::audioOutputName(const juce::ValueTree& target) const
{
    auto* track = resolveTrack(target);
    if (!track) return "Unavailable track";
    if (track->getOutput().getDestinationTrack() != nullptr)
    {
        auto* destination = track->getOutput().getDestinationTrack();
        // The master is the mix end, not a subgroup: it is named without a "Bus:" prefix.
        if (trackRole::read(destination->state) == TrackRole::master) return destination->getName();
        return "Bus: " + destination->getName();
    }
    // A saved track destination that no longer resolves must stay visible, never silently reset.
    if (trackOutputUnresolved(target)) return "Unresolved bus destination";
    if (!midiRoute(*track).isEmpty()) return "External MIDI (legacy)";
    const auto id = audioOutputID(target);
    if (id.isEmpty())
    {
        if (auto* device = track->getOutput().getOutputDevice(false); device && device->isEnabled())
            return "Default: " + device->getAliasOrName();
        return "Default audio (unavailable)";
    }
    for (const auto& device : audioOutputs()) if (device.identifier == id) return device.name;
    return "Unavailable audio output";
}
juce::Result ProjectSession::setAudioOutput(const juce::String& id, const juce::ValueTree& target)
{
    auto* track = resolveTrack(target);
    if (!track) return juce::Result::fail("Track no longer exists.");
    if (id.isNotEmpty())
    {
        const auto available = audioOutputs();
        if (std::none_of(available.begin(), available.end(), [&](const auto& d) { return d.identifier == id; }))
            return juce::Result::fail("Audio output unavailable. Enable its channels in Audio settings.");
    }
    if (id == audioOutputID(target) && midiRoute(*track).isEmpty()) return juce::Result::ok();
    stop();
    edit->getUndoManager().beginNewTransaction("Choose track audio output");
    if (id.isEmpty())
    {
        routeToMainOutput(*track);
    }
    else
    {
        track->getOutput().setOutputToDeviceID(id);
        rememberOutputTrack(*track, nullptr);
    }
    edit->dispatchPendingUpdatesSynchronously();
    modified = true;
    return juce::Result::ok();
}
std::vector<juce::MidiDeviceInfo> ProjectSession::midiOutputs() const
{
    std::vector<juce::MidiDeviceInfo> result;
    auto& devices = engine->getDeviceManager();
    for (int i = 0; i < devices.getNumMidiOutDevices(); ++i)
        if (auto* device = devices.getMidiOutDevice(i))
            result.push_back({device->getName(), device->getDeviceID()});
    return result;
}
std::vector<juce::MidiDeviceInfo> ProjectSession::midiInputs() const
{
    std::vector<juce::MidiDeviceInfo> result;
    for (const auto& device : engine->getDeviceManager().getMidiInDevices())
        if (allMidiInputs(*device)) result.insert(result.begin(), {"Any", device->getDeviceID()});
        else if (device->getDeviceType() == te::InputDevice::physicalMidiDevice)
            result.push_back({device->getName(), device->getDeviceID()});
    return result;
}
juce::String ProjectSession::midiInputID(const juce::ValueTree& target) const
{
    auto* track = resolveTrack(target);
    return track ? track->state["composerMidiInput"].toString() : juce::String();
}
namespace
{
const juce::Identifier monitorModeID { "composerMonitorMode" }, legacyMonitorID { "composerMonitor" };
constexpr auto autoMonitoringKey = "autoMidiMonitoring";
// D67: documents without a mode map the D15 boolean: on stays On, anything else becomes Auto.
ProjectSession::MonitorMode storedMonitorMode(const juce::ValueTree& state)
{
    const auto mode = state[monitorModeID].toString();
    if (mode == "on") return ProjectSession::MonitorMode::on;
    if (mode == "off") return ProjectSession::MonitorMode::off;
    if (mode == "auto") return ProjectSession::MonitorMode::automatic;
    return static_cast<bool>(state[legacyMonitorID]) ? ProjectSession::MonitorMode::on : ProjectSession::MonitorMode::automatic;
}
}
juce::String ProjectSession::autoMonitoringName(AutoMonitoring mode)
{
    switch (mode)
    {
        case AutoMonitoring::manual: return "Manual";
        case AutoMonitoring::onArm: return "On arm";
        case AutoMonitoring::onSelection: return "On selection";
        case AutoMonitoring::onArmOrSelection: return "On arm or selection";
    }
    return {};
}
void ProjectSession::setAutoMonitoring(AutoMonitoring mode)
{
    if (mode == autoMonitoringState) return;
    autoMonitoringState = mode;
    auto& properties = engine->getPropertyStorage().getPropertiesFile();
    properties.setValue(autoMonitoringKey, static_cast<int>(mode));
    properties.saveIfNeeded();
    updateMidiInputs();
}
ProjectSession::MonitorMode ProjectSession::monitorMode(const juce::ValueTree& target) const
{
    auto* track = resolveTrack(target);
    return track ? storedMonitorMode(track->state) : MonitorMode::automatic;
}
bool ProjectSession::autoMonitoringLive(const juce::ValueTree& target) const
{
    auto* track = resolveTrack(target);
    if (!track || !trackKind::isMidi(track->state)
        || storedMonitorMode(track->state) != MonitorMode::automatic) return false;
    const auto mode = autoMonitoringState;
    const bool byArm = mode == AutoMonitoring::onArm || mode == AutoMonitoring::onArmOrSelection;
    const bool bySelection = mode == AutoMonitoring::onSelection || mode == AutoMonitoring::onArmOrSelection;
    if (byArm && static_cast<bool>(track->state["composerRecordArm"])) return true;
    // D06.3 follow-up: the chord editor and a chord take are heard through their listening track.
    if (mode != AutoMonitoring::manual && track->state == chordListeningTrack()) return true;
    if (!bySelection) return false;
    // A take keeps the selection it started with; selecting a folder leaves no active MIDI track.
    if (isRecording()) return track->state == autoMonitorSelectionAtRecord;
    return selectedFolderID.isEmpty() && track->state == selectedTrackIdentity();
}
bool ProjectSession::monitoring(const juce::ValueTree& target) const
{
    auto* track = resolveTrack(target);
    if (!track) return false;
    const auto mode = storedMonitorMode(track->state);
    // A track sharing its external MIDI destination never monitors (D21): ambiguous live routes stay off.
    return (mode == MonitorMode::on || (mode == MonitorMode::automatic && autoMonitoringLive(track->state)))
        && exclusiveMidiRoute(*track, channelTracks(*edit));
}
juce::Result ProjectSession::setMidiInput(const juce::String& id, const juce::ValueTree& target)
{
    auto* track = resolveTrack(target);
    if (!track) return juce::Result::fail("Create a track before choosing a MIDI input.");
    if (!trackKind::isMidi(track->state))
        return juce::Result::fail(trackKind::isAudio(track->state) ? trackKind::midiInputRefusal
                                                                  : "Routing channels and the master do not take MIDI or clip input.");
    if (id.isNotEmpty())
    {
        const auto available = midiInputs();
        if (std::none_of(available.begin(), available.end(), [&](const auto& d) { return d.identifier == id; }))
            return juce::Result::fail("MIDI input unavailable. Choose an available input.");
    }
    if (isRecording()) return juce::Result::fail("Stop recording before changing the input.");
    if (id == midiInputID(target)) return juce::Result::ok();
    stop();
    edit->getUndoManager().beginNewTransaction("Choose MIDI input");
    track->state.setProperty("composerMidiInput", id, &edit->getUndoManager());
    modified = true;
    updateMidiInputs();
    return juce::Result::ok();
}
void ProjectSession::setMonitorMode(MonitorMode mode, const juce::ValueTree& target)
{
    auto* track = resolveTrack(target);
    if (!track || !trackKind::isMidi(track->state)
        || isRecording() || monitorMode(target) == mode) return;
    if (mode != MonitorMode::off && trackDisabled(track->state)) return; // D83
    if (mode == MonitorMode::on && !exclusiveMidiRoute(*track, channelTracks(*edit))) return;
    // Monitoring is a live route change: recording is already excluded above, so playback
    // must keep running while the selected input is forwarded or released.
    auto& undo = edit->getUndoManager();
    undo.beginNewTransaction("Change MIDI monitoring");
    track->state.setProperty(monitorModeID, mode == MonitorMode::on ? "on" : mode == MonitorMode::off ? "off" : "auto", &undo);
    // Older builds read only the boolean: they see On as on and Auto/Off as their manual off.
    track->state.setProperty(legacyMonitorID, mode == MonitorMode::on, &undo);
    modified = true;
    updateMidiInputs();
}
void ProjectSession::cycleMonitorMode(const juce::ValueTree& target)
{
    const auto mode = monitorMode(target);
    setMonitorMode(mode == MonitorMode::automatic ? MonitorMode::on : mode == MonitorMode::on ? MonitorMode::off : MonitorMode::automatic, target);
}
bool ProjectSession::isRecording() const { return edit->getTransport().isRecording() || chordTakeOnly; }
void ProjectSession::updateMidiInputs()
{
    if (!playbackInitialised) return;
    if (recordingTrack.isValid()
        && (recordingInputs != juce::MidiInput::getAvailableDevices()
            || recordingOutputs != juce::MidiOutput::getAvailableDevices()))
    {
        stop();
        return;
    }
    auto& devices = engine->getDeviceManager();
    devices.deviceManager.dispatchPendingMessages();
    devices.dispatchPendingUpdates();
    // D100: MIDI input reaches MIDI tracks only.
    juce::Array<te::AudioTrack*> tracks;
    for (auto* track : channelTracks(*edit))
        if (trackKind::isMidi(track->state)) tracks.add(track);
    const auto midiDevices = devices.getMidiInDevices();
    juce::String anyID;
    for (const auto& device : midiDevices) if (allMidiInputs(*device)) anyID = device->getDeviceID();
    const bool usesAny = anyID.isNotEmpty() && std::any_of(tracks.begin(), tracks.end(), [&](auto* track)
        { return track->state["composerMidiInput"].toString() == anyID; });
    for (const auto& device : midiDevices)
        if (selectableMidiInput(*device))
        {
            const bool assigned = std::any_of(tracks.begin(), tracks.end(), [&](auto* track)
                { return track->state["composerMidiInput"].toString() == device->getDeviceID(); });
            if (assigned || (usesAny && device->getDeviceType() == te::InputDevice::physicalMidiDevice))
            {
                device->setMonitorMode(te::InputDevice::MonitorMode::on);
                device->setEnabled(true);
                // D66: a Replace or New take recording keeps its input from merging until Stop places the take.
                device->mergeRecordings = takeInput.get() != device.get();
                device->replaceExistingClips = false;
                device->updateRetrospectiveBufferLength(capture::windowSeconds); // D65
            }
        }
    edit->getTransport().ensureContextAllocated();
    for (auto* input : edit->getAllInputDevices())
    {
        if (!selectableMidiInput(input->owner)) continue;
        for (auto target : input->getTargets())
        {
            auto* track = te::findTrackForID(*edit, target);
            const bool wanted = track && (dynamic_cast<te::AudioTrack*>(track) == nullptr
                || exclusiveMidiRoute(*static_cast<te::AudioTrack*>(track), tracks))
                && track->state["composerMidiInput"].toString() == input->owner.getDeviceID()
                && (monitoring(track->state) || track->state == recordingTrack);
            if (!wanted) { const auto result = input->removeTarget(target, nullptr); juce::ignoreUnused(result); }
        }
        for (auto* track : tracks)
        {
            const bool recording = track->state == recordingTrack;
            if (!exclusiveMidiRoute(*track, tracks)
                || track->state["composerMidiInput"].toString() != input->owner.getDeviceID()
                || (!monitoring(track->state) && !recording)) continue;
            if (!input->getTargets().contains(track->itemID))
            {
                const auto result = input->setTarget(track->itemID, false, nullptr, 0);
                if (!result) continue;
            }
            input->setRecordingEnabled(track->itemID, recording);
        }
    }
    updateAudioInputs();
    syncLiveInputFeedback();
    syncMacroMidi();
    edit->dispatchPendingUpdatesSynchronously();
}
void ProjectSession::updateRecordingPreview()
{
    if (!isRecording() || !recordingTrack.isValid()) { liveNotes.clear(); return; }
    auto* track = te::findTrackForID(*edit, te::EditItemID::fromProperty(recordingTrack, te::IDs::id));
    if (!track) return;
    for (auto* input : edit->getAllInputDevices())
        if (auto queue = input->getRecordingNotes(track->itemID))
        {
            // Match MidiInputDeviceInstanceBase::applyRecording before converting seconds to beats.
            auto adjustment = static_cast<te::MidiInputDevice&>(input->owner).getManualAdjustmentMs() * 0.001;
            if (input->context.getNodePlayHead() != nullptr)
                adjustment -= static_cast<double>(input->context.getLatencySamples()) / engine->getDeviceManager().getSampleRate();
            juce::MidiMessage message;
            // shortcut: Tracktion's 100-message visual queue may drop bursts; enlarge upstream if lossless previews are required.
            const auto pending = queue->getUsedSlots();
            for (uint32_t i = 0; i < pending && queue->pop(message); ++i)
            {
                const auto beat = edit->tempoSequence.toBeats(te::TimePosition::fromSeconds(message.getTimeStamp() + adjustment)).inBeats();
                const auto localBeat = std::max(0.0, beat - recordingStartBeat);
                if (message.isNoteOn())
                {
                    for (auto& note : liveNotes)
                        if (note.held && note.channel == message.getChannel() && note.value.pitch == message.getNoteNumber())
                        {
                            note.value.duration = std::max(1.0 / 960.0, localBeat - note.value.start);
                            note.held = false;
                        }
                    liveNotes.push_back({{localBeat, 0, message.getNoteNumber(), message.getVelocity()}, message.getChannel(), true});
                }
                else if (message.isNoteOff() || message.isAllNotesOff() || message.isAllSoundOff())
                    for (auto& note : liveNotes)
                        if (note.held && note.channel == message.getChannel()
                            && (!message.isNoteOff() || note.value.pitch == message.getNoteNumber()))
                        {
                            note.value.duration = std::max(1.0 / 960.0, localBeat - note.value.start);
                            note.held = false;
                            if (message.isNoteOff()) break;
                        }
            }
        }
}
std::optional<RecordingPreview> ProjectSession::recordingPreview() const
{
    if (!isRecording() || !recordingTrack.isValid()) return {};
    const auto tracks = channelTracks(*edit);
    for (int i = 0; i < tracks.size(); ++i)
        if (tracks[i]->state == recordingTrack)
        {
            RecordingPreview result;
            result.part = {{}, "Recording", i, recordingStartBeat, std::max(0.05, positionInBeats() - recordingStartBeat)};
            for (const auto& note : liveNotes)
            {
                auto value = note.value;
                if (note.held) value.duration = std::max(1.0 / 960.0, positionInBeats() - recordingStartBeat - value.start);
                // D90: the preview already shows only what the punch keeps.
                if (takePunch)
                {
                    const auto start = recordingStartBeat + value.start;
                    if (start < takePunch->start || start >= takePunch->end) continue;
                    value.duration = std::min(value.duration, takePunch->end - start);
                }
                result.notes.push_back({{}, value});
                result.part.length = std::max(result.part.length, value.start + value.duration);
            }
            return result;
        }
    return {};
}
const ProjectSession::ChannelIndex* ProjectSession::channelIndex() const
{
    if (edit == nullptr || !juce::MessageManager::existsAndIsCurrentThread()) return nullptr;
    if (const auto generation = editGeneration(); channelIndexRead.generation != generation)
    {
        channelIndexRead.tracks.clear();
        channelIndexRead.byID.clear();
        channelIndexRead.clips.clear();
        for (auto* track : channelTracks(*edit))
        {
            channelIndexRead.byID[track->itemID.getRawID()] = channelIndexRead.tracks.size();
            channelIndexRead.tracks.emplace_back(track);
            for (auto* item : track->getClips()) channelIndexRead.clips.emplace(item->itemID.getRawID(), item);
        }
        channelIndexRead.generation = generation;
    }
    return &channelIndexRead;
}
te::AudioTrack* ProjectSession::channelOf(const juce::ValueTree& identity) const { return identity.isValid() ? resolveTrack(identity) : nullptr; }
te::AudioTrack* ProjectSession::resolveTrack(const juce::ValueTree& target) const
{
    if (!target.isValid()) return selectedTrack();
    if (const auto* index = channelIndex())
        if (const auto found = index->byID.find(te::EditItemID::fromID(target).getRawID()); found != index->byID.end())
            if (auto* track = index->tracks[found->second].get(); track != nullptr && track->state == target) return track;
    for (auto* track : channelTracks(*edit))
        if (track->state == target) return track;
    return nullptr;
}
juce::ValueTree ProjectSession::armedTrackIdentity() const
{
    // D106: the armed MIDI track; audio tracks arm independently (armedAudioTracks).
    for (auto* track : channelTracks(*edit))
        if (static_cast<bool>(track->state["composerRecordArm"]) && !trackKind::isAudio(track->state)) return track->state;
    return {};
}
bool ProjectSession::recordArmed(const juce::ValueTree& target) const
{
    auto* track = target.isValid() ? resolveTrack(target) : nullptr;
    return track && static_cast<bool>(track->state["composerRecordArm"]);
}
std::vector<juce::ValueTree> ProjectSession::armedAudioTracks() const
{
    std::vector<juce::ValueTree> result;
    for (auto* track : channelTracks(*edit))
        if (static_cast<bool>(track->state["composerRecordArm"]) && trackKind::isAudio(track->state)) result.push_back(track->state);
    return result;
}
juce::ValueTree ProjectSession::recordingTarget() const
{
    const auto armed = armedTrackIdentity();
    return armed.isValid() ? armed : selectedTrackIdentity();
}
bool ProjectSession::recordingOn(const juce::ValueTree& target) const
{
    return isRecording() && target.isValid() && (target == recordingTrack
        || std::find(recordingAudioTracks.begin(), recordingAudioTracks.end(), target) != recordingAudioTracks.end());
}
juce::Result ProjectSession::toggleRecordArm(const juce::ValueTree& target)
{
    if (!target.isValid()) return juce::Result::fail("Track no longer exists.");
    auto* targetTrack = resolveTrack(target);
    if (!targetTrack) return juce::Result::fail("Track no longer exists.");
    if (static_cast<bool>(targetTrack->state["composerFrozen"])) return juce::Result::fail(frozenMessage); // D81
    if (trackDisabled(targetTrack->state)) return juce::Result::fail("Track is disabled. Enable it to record."); // D83
    if (!trackRole::acceptsClips(trackRole::read(targetTrack->state)))
        return juce::Result::fail("Routing channels and the master cannot be record targets.");
    if (isRecording()) return juce::Result::fail("Stop recording before changing the armed track.");
    edit->getUndoManager().beginNewTransaction("Arm recording track");
    // D106: an audio track arms on its own; arming a MIDI track replaces the previous MIDI arm only.
    if (trackKind::isAudio(targetTrack->state))
        targetTrack->state.setProperty("composerRecordArm", !recordArmed(target), &edit->getUndoManager());
    else
    {
        const bool enable = armedTrackIdentity() != target;
        for (auto* track : channelTracks(*edit))
            if (!trackKind::isAudio(track->state))
                track->state.setProperty("composerRecordArm", enable && track->state == target, &edit->getUndoManager());
    }
    modified = true;
    updateMidiInputs(); // D67: Auto tracks follow the arm
    // Automatic low latency follows the take, not the arm: reopening the device stalls the UI (about a second
    // on Core Audio), so an arm never touches it.
    return juce::Result::ok();
}
void ProjectSession::setTakeLowLatency(bool taking)
{
    if (std::exchange(lowLatencyTake, taking) == taking || !lowLatencyAuto) return;
    if (const auto result = updateLowLatency(); result.failed() && onLowLatencyFailed) onLowLatencyFailed(result.getErrorMessage());
}
juce::Result ProjectSession::record()
{
    if (isRecording()) return juce::Result::ok();
    cancelMidiPreview(); // D102: recording ends a pending MIDI function preview
    monitor->applyCompensation(); // D60: the master's route may have changed since the last publish.
    // D106: the armed audio tracks record with the armed MIDI track. With nothing armed, the selected track
    // records (D15), whichever kind it is.
    auto audioTargets = armedAudioTracks();
    auto target = armedTrackIdentity();
    if (!target.isValid() && audioTargets.empty() && !chordLaneArmed()) target = selectedTrackIdentity();
    if (target.isValid() && trackKind::isAudio(target)) { audioTargets = { target }; target = {}; }
    auto* track = target.isValid() ? resolveTrack(target) : nullptr;
    // D06: an armed chord lane records on its own when no track is armed: the transport plays
    // and only chords are written.
    if (chordLaneArmed() && !track && audioTargets.empty())
    {
        stop();
        if (auto result = play(); result.failed()) return result;
        stopAtEnd = false; // recording never stops at the project end
        beginChordTake();
        chordTakeOnly = true;
        return juce::Result::ok();
    }
    if (!track && audioTargets.empty()) return juce::Result::fail("Choose a MIDI track to record into.");
    if (track)
    {
        if (!trackKind::isMidi(track->state)) return juce::Result::fail("Choose a MIDI track to record into.");
        if (midiInputID(target).isEmpty()) return juce::Result::fail("Choose a MIDI input for the recording track.");
        const auto available = midiInputs();
        if (std::none_of(available.begin(), available.end(), [&](const auto& d) { return d.identifier == midiInputID(target); }))
            return juce::Result::fail("MIDI input disconnected. Choose an available input.");
        auto* plugin = instrument(track);
        const bool sounds = instrumentRackOf(*track) != nullptr || (plugin && plugin->getAudioPluginInstance());
        if (!sounds && midiRoute(*track).isEmpty())
            return juce::Result::fail("Load an instrument or choose a MIDI output for the recording track.");
    }
    if (auto result = checkAudioTargets(audioTargets); result.failed()) return result;
    if (punchOn && !punchRange()) return juce::Result::fail("Punch is on but has no range. Set punch in and out first.");
    stop();
    setTakeLowLatency(true); // D38: before the take's buffers and pool are sized
    if (auto result = preparePlayback(); result.failed()) { setTakeLowLatency(false); return result; }
    // D90: remember what the track holds, so Stop keeps only what the take punched in.
    takePunch = punchOn ? punchRange() : std::nullopt;
    captureCheckpoint = juce::File();
    if (!audioTargets.empty())
    {
        if (auto result = writeRecoveryCheckpoint(audioTargets); result.failed()
            && !std::exchange(recoveryFailed, true) && onRecoveryWarning)
            onRecoveryWarning(result.getErrorMessage());
    }
    notesBeforeTake.clear();
    partsBeforeTake.clear();
    clipsBeforeTake.clear();
    if (track)
    {
        // D66: Replace and New take let Tracktion record into a new part (one take per loop pass), which Stop
        // then places; Merge keeps Tracktion's own merge.
        takeMode = effectiveRecordMode(target);
        for (auto* item : track->getClips()) clipsBeforeTake.push_back(item->state);
        rememberNotesBeforeTransposedTake(*track); // D78
        if (takePunch)
            for (auto* item : track->getClips())
                if (auto* midi = dynamic_cast<te::MidiClip*>(item))
                {
                    partsBeforeTake.push_back(midi->state);
                    for (auto* note : midi->getSequence().getNotes()) notesBeforeTake.push_back(note->state);
                }
    }
    stopAtEnd = false;
    recordingInputs = juce::MidiInput::getAvailableDevices();
    recordingOutputs = juce::MidiOutput::getAvailableDevices();
    engine->getDeviceManager().setMidiDeviceScanIntervalSeconds(0);
    recordingTrack = track ? track->state : juce::ValueTree();
    autoMonitorSelectionAtRecord = selectedFolderID.isEmpty() ? selectedTrackIdentity() : juce::ValueTree();
    recordingStartBeat = positionInBeats();
    liveNotes.clear();
    prepareAudioTake(audioTargets);
    updateMidiInputs();
    // Recreate instances from their state before capture so pending route updates cannot stop a new take.
    edit->getTransport().freePlaybackContext();
    edit->getTransport().ensureContextAllocated();
    edit->getUndoManager().beginNewTransaction(track && audioTargets.empty() ? "Record MIDI" : "Record");
    // A take starts by locating too: the instrument needs the state in force at that position.
    refreshMidiChase();
    // D66: Replace and New take do not play what the take will replace: the target's parts still ahead of the
    // playhead (or under the loop) are muted while it records, and Stop unmutes them before placing it.
    // With punch they keep playing, so the lead-in before punch in is heard.
    takeMuted.clear();
    if (track && takeMode != takes::Mode::merge && !takePunch)
    {
        const auto loop = loopRangeInBeats();
        for (auto* item : track->getClips())
            if (auto* midi = dynamic_cast<te::MidiClip*>(item); midi && !midi->isMuted())
            {
                const auto range = edit->tempoSequence.toBeats(midi->getPosition().time);
                const bool ahead = loopEnabled ? range.getEnd().inBeats() > loop.startBeats && range.getStart().inBeats() < loop.endBeats
                                               : range.getEnd().inBeats() > recordingStartBeat;
                // Transient: never an undo step, so undoing the take cannot leave a part muted.
                if (ahead) { midi->state.setProperty(te::IDs::mute, true, nullptr); takeMuted.push_back(midi->state); }
            }
    }
    // Set last: rebuilding the inputs above reloads their saved merge settings.
    restoreTakeInput();
    if (track && takeMode != takes::Mode::merge)
        if (auto device = captureInput(target))
        {
            takeInput = device;
            takeInputMerge = device->mergeRecordings;
            takeInputReplace = device->replaceExistingClips;
            device->mergeRecordings = false;
            device->replaceExistingClips = false;
        }
    // Tracktion counts in before a take (countInMode); the gate keeps that pre-roll silent but for the click.
    // Armed before Tracktion pre-rolls, at the start it will pick: the loop start when looping, else the playhead.
    if (edit->getNumCountInBeats() > 0)
        countIn::silenceUntilSeconds.store(edit->tempoSequence.toTime(te::BeatPosition::fromBeats(
            loopEnabled ? loopRangeInBeats().startBeats : recordingStartBeat)).inSeconds(), std::memory_order_relaxed);
    else countIn::open();
    auto& recoveryInput = recording::Queue::instance().recoveryInput;
    recoveryInput = [this](const juce::String& id, const juce::File& file, double start, double rate, int channels)
    { registerRecoveryInput(id, file, start, rate, channels); };
    edit->getTransport().record(false);
    recoveryInput = {};
    if (chordLaneArmed()) beginChordTake();
    if (edit->getNumCountInBeats() > 0)
        countIn::silenceUntilSeconds.store(edit->getTransport().getTimeWhenStarted().inSeconds(), std::memory_order_relaxed);
    startAutomationPass();
    if (!isRecording())
    {
        countIn::open();
        takePunch.reset();
        restoreTakeInput();
        unmuteTakeParts();
        recordingTrack = {};
        recordingAudioTracks.clear();
        audioClipsBeforeTake.clear();
        recording::Queue::instance().endTake();
        engine->getDeviceManager().setMidiDeviceScanIntervalSeconds(1);
        updateMidiInputs();
        setTakeLowLatency(false);
        return juce::Result::fail("Recording could not start. Check the input and Audio settings.");
    }
    modified = true;
    return juce::Result::ok();
}
te::AudioTrack* ProjectSession::selectedTrack() const
{
    if (auto* track = channelOf(activeTrack)) return track;
    return clip ? dynamic_cast<te::AudioTrack*>(clip->getTrack()) : nullptr;
}
te::ExternalPlugin* ProjectSession::instrument(te::AudioTrack* track) const
{
    if (!track) return nullptr;
    for (auto* p : track->pluginList)
        if (auto* external = dynamic_cast<te::ExternalPlugin*>(p); external
            && (external->isSynth() || static_cast<bool>(external->state.getProperty("composerInstrument")))) return external;
    return nullptr;
}
te::Plugin* ProjectSession::instrumentSlot(te::AudioTrack* track) const
{
    if (!track) return nullptr;
    if (auto* external = instrument(track)) return external;
    return instrumentRackOf(*track);
}
juce::String ProjectSession::midiOutputID(const juce::ValueTree& target) const
{
    auto* track = resolveTrack(target);
    return track ? midiRoute(*track) : juce::String();
}
te::MidiOutputDevice* ProjectSession::outputDevice(const juce::String& id) const
{
    if (id.isEmpty()) return nullptr;
    auto& devices = engine->getDeviceManager();
    for (int i = 0; i < devices.getNumMidiOutDevices(); ++i)
        if (auto* device = devices.getMidiOutDevice(i); device->getDeviceID() == id) return device;
    return nullptr;
}
void ProjectSession::stop()
{
    // D53: an explicit Stop also ends playlist playback.
    if (playlistOn) setPlaylistPlayback(false);
    if (!edit) return;
    closeConductorPass();
    edit->dispatchPendingUpdatesSynchronously();
    const bool wasRecording = isRecording();
    const bool chordOnly = std::exchange(chordTakeOnly, false);
    std::optional<te::TimePosition> audibleStop;
    if (isPlaying())
        if (auto* context = edit->getTransport().getCurrentPlaybackContext(); context && context->isPlaybackGraphAllocated())
            audibleStop = context->getPendingPositionChange().value_or(context->getAudibleTimelineTime());
    liveNotes.clear();
    auditionKeyUpAll();
    markAutomationStop(); // D62: the pass ends here; it lands after a take has committed its own step
    // A Stop during the count-in returns to where the music was to start, not into the count-in bars.
    const auto countInStart = countIn::silenceUntilSeconds.load(std::memory_order_relaxed);
    countIn::open();
    if (audibleStop && std::isfinite(countInStart) && audibleStop->inSeconds() < countInStart)
        audibleStop = te::TimePosition::fromSeconds(countInStart);
    edit->getTransport().stop(false, false, false);
    // Native Stop may leave the processing/latency-countdown position in transport state.
    // Keep the time actually heard; recording has already committed using its native sync point.
    if (audibleStop)
    {
        edit->getTransport().setPosition(*audibleStop);
        // An unchanged cached position emits no ValueTree event; reposition the native head too.
        if (auto* context = edit->getTransport().getCurrentPlaybackContext()) context->postPosition(*audibleStop);
    }
    stopAtEnd = false;
    // D06: the chords heard join the take's undo step; a chord-only take is a step of its own.
    if (chordTake) commitChordTake(wasRecording && !chordOnly && (recordingTrack.isValid() || !recordingAudioTracks.empty()));
    // D106: Tracktion has written the audio parts on Stop; place them, then the MIDI take as before.
    if (!recordingAudioTracks.empty())
    {
        finishAudioTake();
        if (wasRecording) modified = true;
        if (!recordingTrack.isValid())
        {
            takePunch.reset();
            engine->getDeviceManager().setMidiDeviceScanIntervalSeconds(1);
            updateMidiInputs();
        }
    }
    if (recordingTrack.isValid())
    {
        restoreTakeInput();
        unmuteTakeParts();
        // D78: the take sounded at played + offset; its notes are written at played − offset before they are placed.
        if (auto* track = wasRecording ? resolveTrack(recordingTrack) : nullptr) transposeRecordedTake(*track);
        else notesBeforeTransposedTake.clear();
        if (auto* track = wasRecording && takeMode != takes::Mode::merge ? resolveTrack(recordingTrack) : nullptr)
            applyRecordMode(*track, takeMode, clipsBeforeTake, takePunch);
        else if (wasRecording && takePunch) applyPunch();
        takePunch.reset();
        clipsBeforeTake.clear();
        if (wasRecording && activeTrack == recordingTrack)
            for (auto* track : channelTracks(*edit))
                if (track->state == recordingTrack)
                    for (auto* item : track->getClips())
                        if (auto* midi = dynamic_cast<te::MidiClip*>(item)) clip = midi;
        recordingTrack = {};
        engine->getDeviceManager().setMidiDeviceScanIntervalSeconds(1);
        if (wasRecording) { modified = true; restoreSelection(); }
        // D65: the take's notes are never offered to Capture.
        if (wasRecording) captureNotBefore = captureStreamNow().value_or(captureNotBefore);
        updateMidiInputs();
    }
    endAutomationPass();
    recoveryAfterStop |= wasRecording || chordOnly;
    captureCheckpoint = juce::File();
    setTakeLowLatency(false); // D38: the normal buffer returns once the take is placed
    for (auto* p : te::getAllPlugins(*edit, false)) p->midiPanic();
    for (auto* track : channelTracks(*edit))
        if (auto* device = outputDevice(midiRoute(*track)))
        {
            device->sendNoteOffMessages();
            for (int channel = 1; channel <= 16; ++channel)
            {
                device->fireMessage(juce::MidiMessage::controllerEvent(channel, 64, 0));
                device->fireMessage(juce::MidiMessage::allNotesOff(channel));
                device->fireMessage(juce::MidiMessage::allSoundOff(channel));
            }
        }
}
juce::String ProjectSession::midiOutputOwner(const juce::String& deviceID, const juce::ValueTree& exceptTrack) const
{
    if (deviceID.isEmpty()) return {};
    for (auto* track : channelTracks(*edit))
        if (track->state != exceptTrack && midiRoute(*track) == deviceID) return track->getName();
    return {};
}
juce::Result ProjectSession::setMidiOutput(const juce::String& id, const juce::ValueTree& target)
{
    auto* track = resolveTrack(target);
    if (!track) return juce::Result::fail("Create a track before choosing a MIDI output.");
    // Only a hybrid channel can hold a legacy external MIDI destination; the master is audio only.
    if (!trackKind::isMidi(track->state))
        return juce::Result::fail(trackKind::isAudio(track->state) ? trackKind::instrumentRefusal
                                                                  : "Routing channels and the master do not take an external MIDI destination.");
    if (id.isNotEmpty())
        for (auto* other : channelTracks(*edit))
            if (other != track && midiRoute(*other) == id)
                return juce::Result::fail("MIDI output already belongs to " + other->getName()
                    + ". Choose a dedicated output; shared channels and pedals cannot be muted independently.");
    if (id == midiOutputID(target)) return juce::Result::ok();
    if (id.isNotEmpty())
    {
        auto* device = outputDevice(id);
        if (!device) return juce::Result::fail("MIDI destination unavailable. Choose an available output.");
        if (instrumentSlot(resolveTrack(target)))
            return juce::Result::fail("Remove the hosted instrument before choosing an external MIDI destination.");
        device->setEnabled(true);
        device = outputDevice(id);
        if (!device) return juce::Result::fail("MIDI destination disconnected.");
        if (const auto error = device->openDevice(); error.isNotEmpty()) return juce::Result::fail(error);
    }
    stop();
    edit->getUndoManager().beginNewTransaction("Route selected track");
    if (id.isEmpty())
    {
        routeToMainOutput(*resolveTrack(target));
    }
    else
    {
        resolveTrack(target)->getOutput().setOutputToDeviceID(id);
        rememberOutputTrack(*resolveTrack(target), nullptr);
    }
    stop();
    modified = true;
    return juce::Result::ok();
}
bool ProjectSession::checkMidiConnection()
{
    if (!playbackInitialised) return true;
    bool connected = true;
    for (auto* track : channelTracks(*edit))
    {
        const auto id = midiRoute(*track);
        if (id.isNotEmpty() && !outputDevice(id))
        {
            stop();
            // Legacy routes belong to the document. Missing hardware must not
            // silently rewrite them; explicit FX/audio selection performs migration.
            connected = false;
        }
    }
    return connected;
}
bool ProjectSession::canPlay() const
{
    // Transport navigation is valid even when the project currently has no
    // sounding source. Output routing must not make Play depend on a VI edit.
    return edit && edit->shouldPlay();
}
juce::Result ProjectSession::validateMidiOwnership() const
{
    const auto tracks = channelTracks(*edit);
    for (auto* track : tracks)
        if (!exclusiveMidiRoute(*track, tracks))
            return juce::Result::fail("Tracks share an external MIDI output. Choose a dedicated output for each track before playback or monitoring.");
    return juce::Result::ok();
}
juce::Result ProjectSession::preparePlayback()
{
    if (const auto result = validateArticulationPlayback(); result.failed()) return result;
    if (const auto result = validateMidiOwnership(); result.failed()) return result;
    if (!canPlay()) return juce::Result::fail("This project is not available for playback.");
    if (auto result = initialisePlayback(); result.failed()) return result;
    if (!checkMidiConnection()) return juce::Result::fail("Legacy MIDI destination unavailable. Route retained; load VirtualExternal in FX 1 and configure its MIDI/audio return.");
    for (auto* track : channelTracks(*edit))
    {
        const auto id = midiRoute(*track);
        if (id.isNotEmpty())
        {
            auto* device = outputDevice(id);
            if (!device) return juce::Result::fail("MIDI destination unavailable.");
            device->setEnabled(true);
            device = outputDevice(id);
            if (!device) return juce::Result::fail("MIDI destination disconnected.");
            if (const auto error = device->openDevice(); error.isNotEmpty()) return juce::Result::fail(error);
        }
    }
    edit->dispatchPendingUpdatesSynchronously();
    edit->getTransport().ensureContextAllocated();
    for (auto* p : te::getAllPlugins(*edit, false)) p->midiPanic();
    // Looping is view state: keep the composer's choice instead of switching it off on every play.
    if (loopEnabled) applyLoopRange();
    edit->getTransport().looping = loopEnabled;
    return juce::Result::ok();
}
juce::Result ProjectSession::play() { return startPlayback(true); }
juce::Result ProjectSession::startPlayback(bool allowCountIn)
{
    if (auto result = preparePlayback(); result.failed()) return result;
    // F03: in "last start" mode an anchored run replays the passage from the position it began at;
    // moving the playhead clears that anchor, so a locate always wins.
    auto startBeat = positionInBeats();
    if (playStartModeState == PlayStartMode::previousStart && playAnchor.has_value())
    {
        if (beatIsReachable(*playAnchor)) startBeat = *playAnchor;
        else playAnchor.reset();
        if (std::abs(startBeat - positionInBeats()) > 1e-9)
            edit->getTransport().setPosition(edit->tempoSequence.toTime(te::BeatPosition::fromBeats(startBeat)));
    }
    // shortcut: no Play count-in while the loop is on (Tracktion jumps a looped Play into the loop); a roll-in would allow it.
    const int countBeats = allowCountIn && countInOnPlay() && !loopEnabled ? edit->getNumCountInBeats() : 0;
    const auto startTime = edit->tempoSequence.toTime(te::BeatPosition::fromBeats(startBeat));
    if (countBeats > 0) edit->getTransport().setPosition(edit->tempoSequence.toTime(te::BeatPosition::fromBeats(startBeat - countBeats)));
    // D31: publish the state that is in force at the play position before the first block runs.
    refreshMidiChase();
    // Always set: a gate left armed by a transport that stopped itself must never silence this run.
    if (countBeats > 0) countIn::silenceUntilSeconds.store(startTime.inSeconds(), std::memory_order_relaxed);
    else countIn::open();
    edit->getTransport().play(false);
    // Play clears the click range; set after it, the count-in bars click even with the metronome off.
    if (countBeats > 0)
        edit->setClickTrackRange({ edit->tempoSequence.toTime(te::BeatPosition::fromBeats(startBeat - countBeats)),
                                   edit->tempoSequence.toTime(te::BeatPosition::fromBeats(startBeat - 0.5)) });
    startAutomationPass();
    if (!isPlaying()) { countIn::open(); return juce::Result::fail("Playback could not start. Check Audio settings."); }
    playAnchor = startBeat;
    const auto project = projectRange();
    stopAtEnd = project.end > project.start && startBeat < project.end;
    return juce::Result::ok();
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
bool ProjectSession::isPlaying() const { return edit->getTransport().isPlaying(); }
bool ProjectSession::isLooping() const { return edit != nullptr && edit->getTransport().looping; }
locator::Range ProjectSession::automaticLoop() const
{
    // What the composer is working on: the selected part, otherwise the whole arrangement.
    locator::Range range;
    const auto selection = selectedPart();
    for (const auto& part : parts())
    {
        if (part.identity == selection) return { part.start, part.start + part.length };
        range.end = std::max(range.end, part.start + part.length);
    }
    return range;
}
void ProjectSession::applyLoopRange()
{
    if (edit == nullptr) return;
    // D90: the loop locators, else the automatic loop.
    const auto range = loopLocators().value_or(automaticLoop());
    if (!range.valid() || !beatIsReachable(range.start) || !beatIsReachable(range.end)) return;
    edit->getTransport().setLoopRange(edit->tempoSequence.toTime(te::BeatRange {
        te::BeatPosition::fromBeats(range.start), te::BeatPosition::fromBeats(range.end) }));
}
ProjectSession::LoopRange ProjectSession::loopRangeInBeats() const
{
    LoopRange result;
    if (edit == nullptr) return result;
    const auto range = edit->getTransport().getLoopRange();
    result.startBeats = edit->tempoSequence.toBeats(range.getStart()).inBeats();
    result.endBeats = edit->tempoSequence.toBeats(range.getEnd()).inBeats();
    return result;
}
juce::Result ProjectSession::setLooping(bool enabled)
{
    if (edit == nullptr) return juce::Result::fail("No composition is open.");
    if (enabled) applyLoopRange();
    loopEnabled = enabled;
    edit->getTransport().looping = enabled;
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
double ProjectSession::positionInBeats() const
{
    return edit->tempoSequence.toBeats(edit->getTransport().getPosition()).inBeats();
}
double ProjectSession::displayPositionInBeats() const
{
    const auto latency = monitor != nullptr && isPlaying() ? monitor->compensationSeconds() : 0.0;
    if (latency <= 0) return positionInBeats();
    const auto heard = std::max(0.0, edit->getTransport().getPosition().inSeconds() - latency);
    return edit->tempoSequence.toBeats(te::TimePosition::fromSeconds(heard)).inBeats();
}
int ProjectSession::masterOutputPair() const
{
    auto* track = edit != nullptr ? resolveTrack(masterTrackIdentity()) : nullptr;
    auto* output = track != nullptr ? dynamic_cast<te::WaveOutputDevice*>(track->getOutput().getOutputDevice(false)) : nullptr;
    if (output == nullptr) output = engine->getDeviceManager().getDefaultWaveOutDevice();
    if (output == nullptr || output->getChannels().getNumChannels() == 0) return -1;
    return output->getChannels()[0].indexInDevice / 2;
}
bool ProjectSession::beatIsReachable(double beat) const
{
    return std::isfinite(beat) && beat >= 0 && beat <= 1000000
        && edit->tempoSequence.toTime(te::BeatPosition::fromBeats(beat)) <= te::Edit::getMaximumEditEnd();
}
juce::Result ProjectSession::moveTransport(double beat)
{
    if (!beatIsReachable(beat))
        return juce::Result::fail("Position is outside the project range.");
    edit->getTransport().setPosition(edit->tempoSequence.toTime(te::BeatPosition::fromBeats(beat)));
    // F03: a locate invalidates the "last start" anchor; the next Play follows the playhead.
    playAnchor.reset();
    return juce::Result::ok();
}
juce::Result ProjectSession::seek(double beat)
{
    if (!beatIsReachable(beat))
        return juce::Result::fail("Position is outside the project range.");
    // A locate while playing keeps playing from the new position, without a count-in; the
    // stop/start pair releases notes and closes/reopens the automation pass. Recording still stops.
    const bool resume = isPlaying() && !isRecording();
    stop();
    auto result = moveTransport (beat);
    if (result.failed()) return result;
    if (resume) return startPlayback(false); // publishes the chase snapshot before the first block
    refreshMidiChase();
    return result;
}
juce::Result ProjectSession::scrub(double beat)
{
    // A drag repeats this call on every mouse move: while playing each move relocates the running
    // transport through seek(); a recording take is halted by the press's seek().
    if (isPlaying() || isRecording()) return seek(beat);
    // D31: the chase snapshot does not depend on the position; the press's seek() and play() publish it.
    return moveTransport (beat);
}
juce::Result ProjectSession::seekInSelectedPart(double localBeat)
{
    if (!clip || !std::isfinite(localBeat) || localBeat < 0 || localBeat > editorLengthInBeats())
        return juce::Result::fail("Position is outside the selected part.");
    return seek(editorOriginInBeats() + localBeat);
}
juce::Result ProjectSession::scrubInSelectedPart(double localBeat)
{
    if (!clip || !std::isfinite(localBeat) || localBeat < 0 || localBeat > editorLengthInBeats())
        return juce::Result::fail("Position is outside the selected part.");
    return scrub(editorOriginInBeats() + localBeat);
}
double ProjectSession::tempo() const
{
    return edit->tempoSequence.getBpmAt(edit->getTransport().getPosition());
}
juce::Result ProjectSession::setTempo(double bpm)
{
    if (!std::isfinite(bpm) || bpm < te::TempoSetting::minBPM || bpm > te::TempoSetting::maxBPM)
        return juce::Result::fail("Tempo must be between 20 and 300 BPM.");
    auto& setting = edit->tempoSequence.getTempoAt(edit->getTransport().getPosition());
    if (setting.getBpm() == bpm) return juce::Result::ok();
    stop();
    edit->getUndoManager().beginNewTransaction("Change tempo");
    applyTempo(bpm);
    return juce::Result::ok();
}
void ProjectSession::applyTempo(double bpm)
{
    // The segment's BPM moves every later beat in time; the playhead keeps its musical position.
    const auto beat = positionInBeats();
    const AudioTimeLock audioLock(*edit); // D05: audio parts stay in real time
    edit->tempoSequence.getTempoAt(edit->getTransport().getPosition()).setBpm(bpm);
    edit->getTransport().setPosition(edit->tempoSequence.toTime(te::BeatPosition::fromBeats(beat)));
    modified = true;
}
juce::Result ProjectSession::tapTempo(double seconds)
{
    if (!std::isfinite(seconds)) return juce::Result::fail("Invalid tap time.");
    if (tapEdit != edit.get()) { tapSequence.reset(); tapInhibitor.reset(); tapEdit = edit.get(); }
    if (conductorOn)
    {
        if (isPlaying() && !isRecording()) conductTap(seconds);
        return juce::Result::ok();
    }
    tapSequence.add(seconds);
    if (tapSequence.taps() == 1) tapInhibitor.reset();
    if (onTap) onTap();
    const auto bpm = tapSequence.bpm(timeSignatureAt(positionInBeats()).denominator);
    if (!bpm || edit->tempoSequence.getTempoAt(edit->getTransport().getPosition()).getBpm() == *bpm)
        return juce::Result::ok();
    // One sequence, one undo step: later taps join the transaction while nothing else has started one.
    auto& undo = edit->getUndoManager();
    if (!tapInhibitor || undo.getCurrentTransactionName() != "Tap tempo")
    {
        undo.beginNewTransaction("Tap tempo");
        tapInhibitor.emplace(*edit);
    }
    applyTempo(*bpm);
    return juce::Result::ok();
}

void ProjectSession::setConductorEnabled(bool on)
{
    if (!on) closeConductorPass();
    conductorOn = on;
}
std::vector<conductor::Point> ProjectSession::tempoPoints() const
{
    std::vector<conductor::Point> points;
    for (auto* setting : edit->tempoSequence.getTempos())
        points.push_back({ setting->getStartBeat().inBeats(), setting->getBpm(), setting->getCurve() });
    return points;
}
juce::Result ProjectSession::setTempoPoints(const std::vector<conductor::Point>& map, const juce::String& undoName)
{
    if (map.empty() || map.front().beat != 0)
        return juce::Result::fail("The tempo map must start at beat 0.");
    for (size_t i = 0; i < map.size(); ++i)
    {
        const auto& p = map[i];
        if (!std::isfinite(p.beat) || !std::isfinite(p.bpm) || p.bpm < tempo::minBpm || p.bpm > tempo::maxBpm)
            return juce::Result::fail("Tempo must be between 20 and 300 BPM.");
        if (i > 0 && p.beat <= map[i - 1].beat)
            return juce::Result::fail("Tempo points must be in increasing beat order.");
        if (p.beat > edit->tempoSequence.toBeats(te::Edit::getMaximumEditEnd()).inBeats())
            return juce::Result::fail("Tempo point is past the end of the project.");
    }
    closeConductorPass();
    if (map == tempoPoints()) return juce::Result::ok();
    auto& undo = edit->getUndoManager();
    undo.beginNewTransaction(undoName);
    writeTempoMap(map);
    undo.beginNewTransaction();
    return juce::Result::ok();
}
void ProjectSession::conductTap(double seconds)
{
    if (conductorPass && seconds - conductorPass->lastTap > tap::resetSeconds) closeConductorPass();
    if (!conductorPass)
    {
        conductorPass = ConductorPass { edit.get(), tempoPoints() };
        conductorPass->inhibitor.emplace(*edit);
        tapSequence.reset();
    }
    auto& pass = *conductorPass;
    tapSequence.add(seconds);
    if (onTap) onTap();
    const auto position = positionInBeats();
    const auto denominator = timeSignatureAt(position).denominator;
    pass.unit = 4.0 / denominator;
    pass.lastTap = seconds;
    pass.lastBeat = std::round(position / pass.unit) * pass.unit;
    const auto bpm = tapSequence.bpm(denominator);
    if (!bpm) return;
    conductor::addTap(pass.taps, pass.lastBeat, *bpm);
    if (pass.taps.size() == 1) edit->getUndoManager().beginNewTransaction("Conductor");
    writeTempoMap(conductor::punch(pass.original, pass.taps, std::nullopt));
}
void ProjectSession::closeConductorPass()
{
    auto pass = std::exchange(conductorPass, std::nullopt);
    // A pass that wrote nothing, or belongs to a document that is gone, leaves the map alone.
    if (!pass || pass->taps.empty() || pass->edit != edit.get()) return;
    writeTempoMap(conductor::punch(pass->original, pass->taps, pass->taps.back().beat + pass->unit));
}
void ProjectSession::updateTapState(double seconds)
{
    if (tapInhibitor && (tapEdit != edit.get() || tapSequence.taps() == 0 || seconds - tapSequence.times.back() > tap::resetSeconds))
        tapInhibitor.reset();
    if (!conductorPass) return;
    if (conductorPass->edit != edit.get()) { conductorPass.reset(); return; }
    // A loop wrap or a seek back lands well before the last tapped beat.
    if (!isPlaying() || isRecording() || seconds - conductorPass->lastTap > tap::resetSeconds
        || positionInBeats() < conductorPass->lastBeat - conductorPass->unit)
        closeConductorPass();
}
void ProjectSession::writeTempoMap(const std::vector<conductor::Point>& map)
{
    // Parts stay on their beats. Stopped, the playhead keeps its beat; playing, it keeps its time:
    // relocating a running transport makes Tracktion re-strike every held note (D41 taps).
    const auto beat = positionInBeats();
    auto& sequence = edit->tempoSequence;
    const AudioTimeLock audioLock(*edit); // D05: audio parts stay in real time
    te::EditTimecodeRemapperSnapshot snap;
    snap.savePreChangeState(*edit);
    for (int i = sequence.getNumTempos(); --i > 0;) sequence.removeTempo(i, false);
    sequence.getTempo(0)->set(te::BeatPosition(), map.front().bpm, map.front().curve, false);
    for (size_t i = 1; i < map.size(); ++i)
        sequence.insertTempo(te::BeatPosition::fromBeats(map[i].beat), map[i].bpm, map[i].curve);
    snap.remapEdit(*edit);
    if (!isPlaying()) edit->getTransport().setPosition(sequence.toTime(te::BeatPosition::fromBeats(beat)));
    modified = true;
}

std::vector<meter::Change> ProjectSession::timeSignatures() const
{
    std::vector<meter::Change> changes;
    if (!edit) return changes;
    for (auto* setting : edit->tempoSequence.getTimeSigs())
        if (setting != nullptr)
            changes.push_back({ setting->getStartBeat().inBeats(), setting->numerator.get(), setting->denominator.get() });
    return changes;
}

meter::Change ProjectSession::timeSignatureAt(double beat) const
{
    // The map has to outlive the lookup: changeAt returns a pointer into it.
    const auto changes = timeSignatures();
    if (const auto* change = meter::changeAt(changes, beat)) return *change;
    return {};
}

std::vector<meter::Bar> ProjectSession::barsInRange(double fromBeat, double toBeat) const
{
    return meter::barsBetween(timeSignatures(), fromBeat, toBeat);
}

juce::Result ProjectSession::toggleRulerRow(timecode::Format format)
{
    const auto next = timecode::toggled(rulerRowsState, format);
    if (!next) return juce::Result::fail("The ruler keeps at least one row.");
    rulerRowsState = *next;
    return juce::Result::ok();
}

namespace
{
const juce::StringArray rateIDs { "fps23976", "fps24", "fps25", "fps2997", "fps2997drop", "fps30", "fps50", "fps5994", "fps5994drop", "fps60" };
}

timecode::Rate ProjectSession::timecodeRate() const
{
    const auto index = edit ? rateIDs.indexOf(edit->state["composerTimecodeRate"].toString()) : -1;
    return index >= 0 ? timecode::rates[static_cast<size_t>(index)] : timecode::Rate::fps25;
}

juce::String ProjectSession::timecodeStart() const
{
    const auto saved = edit ? edit->state["composerTimecodeStart"].toString() : juce::String();
    return timecode::parse(saved.toStdString(), timecodeRate()) ? saved : juce::String("00:00:00:00");
}

std::int64_t ProjectSession::timecodeStartFrame() const
{
    const auto fields = timecode::parse(timecodeStart().toStdString(), timecodeRate());
    return fields ? timecode::frameOf(*fields, timecodeRate()) : 0;
}

juce::Result ProjectSession::setTimecode(timecode::Rate rate, const juce::String& start)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    const auto fields = timecode::parse(start.trim().toStdString(), rate);
    if (!fields)
        return juce::Result::fail("The start timecode must be hh:mm:ss:ff below 24 hours, with frames below "
                                  + juce::String(timecode::nominal(rate))
                                  + (timecode::isDrop(rate) ? "; drop-frame skips the first " + juce::String(timecode::dropped(rate)) + " frames of each minute except every tenth." : juce::String(".")));
    const auto label = juce::String(timecode::text(*fields, rate));
    if (rate == timecodeRate() && label == timecodeStart()) return juce::Result::ok();
    auto& undo = edit->getUndoManager();
    undo.beginNewTransaction("Change timecode");
    edit->state.setProperty("composerTimecodeRate", rateIDs[static_cast<int>(rate)], &undo);
    edit->state.setProperty("composerTimecodeStart", label, &undo);
    modified = true;
    return juce::Result::ok();
}

double ProjectSession::secondsAtBeat(double beat) const
{
    return edit->tempoSequence.toTime(te::BeatPosition::fromBeats(std::max(0.0, beat))).inSeconds();
}

double ProjectSession::beatAtSeconds(double seconds) const
{
    return edit->tempoSequence.toBeats(te::TimePosition::fromSeconds(std::max(0.0, seconds))).inBeats();
}

double ProjectSession::displaySampleRate() const
{
    if (const auto rate = engine->getDeviceManager().getSampleRate(); rate > 0) lastSampleRate = rate;
    return lastSampleRate;
}

juce::String ProjectSession::formatPosition(timecode::Format format, double beat) const
{
    beat = std::max(0.0, beat);
    switch (format)
    {
        case timecode::Format::bars:
        {
            meter::Bar bar;
            if (!meter::barAt(timeSignatures(), beat, bar)) return "1.1.000";
            // Beats count in the meter's denominator; ticks are Tracktion's 960 per quarter.
            const auto unit = 4.0 / bar.denominator;
            const auto offset = (beat - bar.start) / unit + 1.0e-9;
            const auto ticks = static_cast<int>(std::floor((offset - std::floor(offset)) * 960.0 * unit));
            return juce::String(bar.number) + "." + juce::String(static_cast<int>(offset) + 1) + "."
                 + juce::String(ticks).paddedLeft('0', 3);
        }
        case timecode::Format::timecode:
        {
            const auto rate = timecodeRate();
            return timecode::text(timecode::fieldsOf(timecode::frameAt(secondsAtBeat(beat), rate, timecodeStartFrame()), rate), rate);
        }
        case timecode::Format::time: return timecode::clock(secondsAtBeat(beat));
        case timecode::Format::samples: return juce::String(timecode::sampleAt(secondsAtBeat(beat), displaySampleRate()));
    }
    return {};
}

std::optional<double> ProjectSession::parsePosition(timecode::Format format, const juce::String& input) const
{
    const auto text = input.trim();
    if (text.isEmpty()) return std::nullopt;
    switch (format)
    {
        case timecode::Format::bars:
        {
            // bar[.beat[.tick]], 1-based bar and beat, beats in the bar's denominator.
            const auto parts = juce::StringArray::fromTokens(text, ".", "");
            if (parts.size() > 3 || !parts.joinIntoString("").containsOnly("0123456789")) return std::nullopt;
            const int number = parts[0].getIntValue(), beatIndex = parts.size() > 1 ? parts[1].getIntValue() : 1,
                      ticks = parts.size() > 2 ? parts[2].getIntValue() : 0;
            if (number < 1 || number > 100000 || beatIndex < 1) return std::nullopt;
            // No bar is longer than 64/1, so bar `number` starts before number * 256 beats.
            const auto bars = meter::barsBetween(timeSignatures(), 0, number * 256.0);
            const auto it = std::find_if(bars.begin(), bars.end(), [number](const meter::Bar& bar) { return bar.number == number; });
            if (it == bars.end()) return std::nullopt;
            const auto found = *it;
            const auto unit = 4.0 / found.denominator;
            const auto offset = (beatIndex - 1) * unit + ticks / 960.0;
            if (offset >= found.length - 1.0e-9) return std::nullopt;
            return found.start + offset;
        }
        case timecode::Format::timecode:
        {
            const auto rate = timecodeRate();
            const auto fields = timecode::parse(text.toStdString(), rate);
            if (!fields) return std::nullopt;
            auto frame = timecode::frameOf(*fields, rate);
            // A label before the start belongs to the next day, so 00:00:10:00 after 23:59:00:00 stays reachable.
            if (frame < timecodeStartFrame()) frame += timecode::framesPerDay(rate);
            return beatAtSeconds(timecode::secondsAt(frame, rate, timecodeStartFrame()));
        }
        case timecode::Format::time:
        {
            const auto seconds = timecode::parseClock(text.toStdString());
            return seconds ? std::optional<double>(beatAtSeconds(*seconds)) : std::nullopt;
        }
        case timecode::Format::samples:
            if (!text.containsOnly("0123456789")) return std::nullopt;
            return beatAtSeconds(static_cast<double>(text.getLargeIntValue()) / displaySampleRate());
    }
    return std::nullopt;
}

void ProjectSession::setGridSetting(grid::Setting setting)
{
    if (grid::isValue(setting.value)) gridState = setting;
}

int ProjectSession::gridValue(double beat, double pixelsPerBeat) const
{
    return grid::resolve(gridState, pixelsPerBeat, meter::barLength(timeSignatureAt(beat)));
}

double ProjectSession::gridStep(double beat, double pixelsPerBeat) const
{
    if (gridState.mode == grid::Mode::free) return 0;
    meter::Bar containing;
    const auto length = meter::barAt(timeSignatures(), beat, containing) ? containing.length : 4.0;
    return grid::step(gridValue(beat, pixelsPerBeat), gridState.feel, length);
}

double ProjectSession::snapToGrid(double beat, double pixelsPerBeat, grid::Rounding rounding) const
{
    if (gridState.mode == grid::Mode::free) return beat;
    return grid::snap(timeSignatures(), gridValue(beat, pixelsPerBeat), gridState.feel, beat, rounding);
}

std::vector<double> ProjectSession::gridLines(double fromBeat, double toBeat, double pixelsPerBeat) const
{
    if (gridState.mode == grid::Mode::free)
        return grid::lines(timeSignatures(), 16, grid::Feel::straight, fromBeat, toBeat);
    return grid::lines(timeSignatures(), gridValue(fromBeat, pixelsPerBeat), gridState.feel, fromBeat, toBeat);
}

juce::Result ProjectSession::setTimeSignature(double beat, int numerator, int denominator)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    if (!meter::isValid(numerator, denominator))
        return juce::Result::fail("A time signature needs 1-64 beats over 1, 2, 4, 8, 16 or 32.");
    if (!std::isfinite(beat) || beat < 0 || beat > 1000000.0)
        return juce::Result::fail("The time signature position is outside the project.");
    // Tracktion snaps time signatures to whole beats, so the beat axis and the bar grid stay aligned.
    const auto snapped = std::round(beat);
    auto& sequence = edit->tempoSequence;
    te::TimeSigSetting::Ptr setting;
    for (auto* existing : sequence.getTimeSigs())
        if (existing != nullptr && std::abs(existing->getStartBeat().inBeats() - snapped) < 1.0e-6)
        {
            setting = existing;
            break;
        }
    // One transaction: inserting the change and choosing its meter undo as a single action.
    edit->getUndoManager().beginNewTransaction("Change time signature");
    const AudioTimeLock audioLock(*edit); // D05: audio parts stay in real time
    if (setting == nullptr) setting = sequence.insertTimeSig(te::BeatPosition::fromBeats(snapped));
    if (setting == nullptr) return juce::Result::fail("The time signature could not be created.");
    setting->numerator = numerator;
    setting->denominator = denominator;
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::removeTimeSignature(double beat)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    if (!std::isfinite(beat)) return juce::Result::fail("The time signature position is outside the project.");
    const auto snapped = std::round(beat);
    auto& sequence = edit->tempoSequence;
    for (int index = 1; index < sequence.getNumTimeSigs(); ++index)
        if (auto* setting = sequence.getTimeSig(index))
            if (std::abs(setting->getStartBeat().inBeats() - snapped) < 1.0e-6)
            {
                edit->getUndoManager().beginNewTransaction("Remove time signature");
                const AudioTimeLock audioLock(*edit); // D05: audio parts stay in real time
                sequence.removeTimeSig(index);
                modified = true;
                return juce::Result::ok();
            }
    return juce::Result::fail("There is no time signature change in that bar.");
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
// Creates an audio channel with its role and name already in the state, so one undo
// removes the whole channel instead of leaving a half-configured track behind.
te::AudioTrack* ProjectSession::insertChannel(const juce::String& name, TrackRole channelRole, juce::Colour colour, TrackKind musicalKind)
{
    juce::ValueTree state(te::IDs::TRACK);
    state.setProperty(te::IDs::name, name, nullptr);
    if (channelRole != TrackRole::hybrid)
        state.setProperty(trackRole::property, trackRole::toString(channelRole), nullptr);
    else
        state.setProperty(trackKind::property, trackKind::toString(musicalKind), nullptr);
    // Non-master channels are inserted before the master, so the master stays the last model
    // channel and the model order keeps matching the musical order the composer sees.
    auto point = te::TrackInsertPoint::getEndOfTracks(*edit);
    if (channelRole != TrackRole::master)
        for (auto* existing : channelTracks(*edit))
            if (trackRole::read(existing->state) == TrackRole::master)
            {
                point = te::TrackInsertPoint(*existing, true);
                break;
            }
    auto inserted = edit->insertTrack(point, state, nullptr);
    auto* track = dynamic_cast<te::AudioTrack*>(inserted.get());
    if (track == nullptr) return nullptr;
    track->pluginList.addDefaultTrackPlugins(false);
    // Tracktion's own setter writes the colour in its stored form, inside the caller's transaction.
    if (colour.getAlpha() > 0) track->setColour(colour);
    // Every new channel feeds the master, exactly like the channels migrated into it; only the
    // master itself feeds the hardware output.
    if (channelRole != TrackRole::master) routeToMainOutput(*track);
    // Inserting a channel shifts the ordinal numbers Tracktion uses for track outputs.
    reconcileRouting();
    return track;
}
juce::String ProjectSession::nextChannelName(TrackRole kind) const
{
    // MIDI and audio tracks number among musical channels; FX and buses among their own role, never by
    // aux bus, because D58 sidechain buses take bus numbers too.
    int number = 1;
    for (auto* other : channelTracks(*edit))
    {
        const auto existing = trackRole::read(other->state);
        if (kind == TrackRole::hybrid ? existing != TrackRole::master : existing == kind) ++number;
    }
    const juce::String prefix = kind == TrackRole::fx ? "FX " : kind == TrackRole::bus ? "Bus " : "Track ";
    return prefix + juce::String(number);
}
// FX and bus channels both own an Aux Return, so both can receive sends (D93).
te::AudioTrack* ProjectSession::insertRoutingChannel(const juce::String& name, TrackRole kind, juce::Colour colour)
{
    const int bus = nextFreeAuxBus(*edit);
    auto plugin = edit->getPluginCache().createNewPlugin(createPluginState(te::AuxReturnPlugin::xmlTypeName, bus));
    if (plugin == nullptr) return nullptr;
    auto* track = insertChannel(name, kind, colour);
    if (track == nullptr) return nullptr;
    track->pluginList.insertPlugin(plugin, 0, nullptr);
    edit->setAuxBusName(bus, track->getName());
    return track;
}
juce::Result ProjectSession::addTrack()
{
    NewTracks request;
    return addTracks(request);
}
juce::Result ProjectSession::addAudioTrack()
{
    NewTracks request;
    request.kind = TrackKind::audio;
    return addTracks(request);
}
juce::Result ProjectSession::addFxTrack()
{
    NewTracks request;
    request.role = TrackRole::fx;
    return addTracks(request);
}
juce::Result ProjectSession::addBusTrack()
{
    NewTracks request;
    request.role = TrackRole::bus;
    return addTracks(request);
}
juce::Result ProjectSession::addTracks(const NewTracks& request, std::vector<juce::ValueTree>* created)
{
    if (request.role == TrackRole::master) return juce::Result::fail("A document has exactly one master.");
    if (request.count < 1 || request.count > 64) return juce::Result::fail("Create between 1 and 64 tracks.");
    auto* output = request.output.isValid() ? resolveTrack(request.output) : nullptr;
    if (request.output.isValid() && (output == nullptr || trackRole::read(output->state) != TrackRole::bus))
        return juce::Result::fail("The chosen output bus no longer exists.");
    const bool folder = request.folder && request.role == TrackRole::hybrid;
    if (request.role != TrackRole::hybrid) stop();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(request.count == 1 ? "New track" : "New tracks");
    const auto base = request.baseName.trim();
    std::vector<juce::ValueTree> made;
    for (int i = 0; i < request.count; ++i)
    {
        const auto name = base.isEmpty() ? nextChannelName(request.role)
                        : request.count == 1 ? base : base + " " + juce::String(i + 1);
        auto* track = request.role == TrackRole::hybrid ? insertChannel(name, request.role, request.colour, request.kind)
                                                        : insertRoutingChannel(name, request.role, request.colour);
        if (track == nullptr) { history.undoCurrentTransactionOnly(); return juce::Result::fail("Unable to create the track."); }
        made.push_back(track->state);
    }
    if (request.newBus)
        output = insertRoutingChannel(base.isEmpty() ? nextChannelName(TrackRole::bus) : base + " Bus", TrackRole::bus);
    if (output != nullptr)
        for (const auto& identity : made)
            if (auto* track = resolveTrack(identity); track != nullptr && !routingWouldCycle(*track, *output))
                routeOutputTo(*track, *output);
    if (folder)
    {
        auto list = folderList(true);
        const auto folderID = nextFolderId();
        juce::ValueTree definition(trackFolder::folder);
        definition.setProperty(trackFolder::id, folderID, nullptr);
        definition.setProperty(trackFolder::name, base.isEmpty() ? juce::String("Folder") : base, nullptr);
        if (request.colour.getAlpha() > 0)
            definition.setProperty(trackFolder::colour, static_cast<juce::int64>(request.colour.getARGB()), nullptr);
        list.addChild(definition, -1, &history);
        for (auto identity : made) identity.setProperty(trackFolder::trackProperty, folderID, &history);
        selectedFolderID = folderID;
    }
    setActiveTrack(made.front());
    modified = true;
    if (created != nullptr) *created = made;
    return juce::Result::ok();
}
void ProjectSession::routeOutputTo(te::AudioTrack& source, te::AudioTrack& destination)
{
    source.getOutput().setOutputToTrack(&destination);
    // Re-resolve even when the saved destination string is unchanged: a route that was
    // unresolved after a reopen becomes valid again when the user reselects the bus.
    source.getOutput().updateOutput();
    rememberOutputTrack(source, &destination);
}
juce::Result ProjectSession::sendToNewChannel(const std::vector<juce::ValueTree>& sources, TrackRole kind)
{
    if (kind != TrackRole::fx && kind != TrackRole::bus) return juce::Result::fail("Sends feed FX or bus tracks.");
    std::vector<te::AudioTrack*> senders;
    for (const auto& identity : sources)
        if (auto* track = resolveTrack(identity); track != nullptr && trackRole::acceptsSends(trackRole::read(track->state)))
            senders.push_back(track);
    if (senders.empty()) return juce::Result::fail("Select a track that can send.");
    stop();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(kind == TrackRole::fx ? "Send to new FX track" : "Send to new bus");
    auto* destination = insertRoutingChannel(nextChannelName(kind), kind);
    auto* ret = destination != nullptr ? findAuxReturn(*destination) : nullptr;
    if (ret == nullptr) { history.undoCurrentTransactionOnly(); return juce::Result::fail("Unable to create the track."); }
    const int bus = auxBusOf(*ret);
    for (auto* track : senders)
        if (!insertSend(*track, bus, false)) { history.undoCurrentTransactionOnly(); return juce::Result::fail("Unable to create the aux send."); }
    // The composer is still working on the sources, so the first one stays selected.
    setActiveTrack(senders.front()->state);
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::routeToNewBus(const std::vector<juce::ValueTree>& sources)
{
    std::vector<te::AudioTrack*> routed;
    for (const auto& identity : sources)
        if (auto* track = resolveTrack(identity); track != nullptr && trackRole::read(track->state) != TrackRole::master)
            routed.push_back(track);
    if (routed.empty()) return juce::Result::fail("Select the tracks to route to a new bus.");
    // The common name prefix, trimmed back to a word boundary: "Violins 1", "Violins 2" -> "Violins Bus".
    auto prefix = routed.front()->getName();
    for (auto* track : routed)
        while (prefix.isNotEmpty() && !track->getName().startsWith(prefix)) prefix = prefix.dropLastCharacters(1);
    if (routed.size() > 1 && prefix != routed.front()->getName())
        prefix = prefix.trimEnd().trimCharactersAtEnd("0123456789-_ ").trimEnd();
    stop();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Route to new bus");
    auto* bus = insertRoutingChannel(prefix.isEmpty() ? nextChannelName(TrackRole::bus) : prefix + " Bus", TrackRole::bus);
    if (bus == nullptr) { history.undoCurrentTransactionOnly(); return juce::Result::fail("Unable to create the bus."); }
    for (auto* track : routed) routeOutputTo(*track, *bus);
    setActiveTrack(bus->state);
    modified = true;
    return juce::Result::ok();
}
void ProjectSession::assignTrackKinds()
{
    for (auto* track : channelTracks(*edit))
    {
        if (trackRole::read(track->state) != TrackRole::hybrid || track->state.hasProperty(trackKind::property)) continue;
        bool midiParts = false;
        for (auto* item : track->getClips()) midiParts = midiParts || dynamic_cast<te::MidiClip*>(item) != nullptr;
        const bool audio = track->state["composerAudioInput"].toString().isNotEmpty() && instrumentSlot(track) == nullptr && !midiParts;
        // A MIDI track keeps an older audio input and its monitoring flag in the state, inactive (D100).
        track->state.setProperty(trackKind::property, trackKind::toString(audio ? TrackKind::audio : TrackKind::midi), nullptr);
    }
}
void ProjectSession::ensureBusReturns()
{
    // D93: buses saved before they could receive sends gain their aux return at open time.
    for (auto* track : channelTracks(*edit))
        if (trackRole::read(track->state) == TrackRole::bus && findAuxReturn(*track) == nullptr)
            if (auto plugin = edit->getPluginCache().createNewPlugin(
                    createPluginState(te::AuxReturnPlugin::xmlTypeName, nextFreeAuxBus(*edit))))
            {
                track->pluginList.insertPlugin(plugin, 0, nullptr);
                edit->setAuxBusName(auxBusOf(*findAuxReturn(*track)), track->getName());
            }
}
juce::ValueTree ProjectSession::masterTrackIdentity() const
{
    if (edit == nullptr) return {};
    for (auto* track : channelTracks(*edit))
        if (trackRole::read(track->state) == TrackRole::master) return track->state;
    return {};
}
bool ProjectSession::hasMasterTrack() const { return masterTrackIdentity().isValid(); }
bool ProjectSession::neutraliseEngineMaster()
{
    // D80 (composer, 2026-11-20): Tracktion's own master volume stage starts at -3 dB and is no composer control, so
    // everything played sat 3 dB under the faders and the stems did not sum to the mix. It is held at 0 dB and
    // centred; the Master channel (D29) is the composer's master. An import-time conversion, like the master.
    if (edit == nullptr) return false;
    auto master = edit->getMasterVolumePlugin();
    if (master == nullptr) return false;
    const bool changed = std::abs(master->getVolumeDb()) > 1.0e-4f || std::abs(master->getPan()) > 1.0e-4f;
    if (changed)
    {
        master->setVolumeDb(0.0f);
        master->setPan(0.0f);
    }
    return changed;
}
bool ProjectSession::ensureMasterTrack()
{
    if (edit == nullptr || hasMasterTrack()) return false;
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Create master track");
    auto* master = insertChannel(masterTrackName, TrackRole::master);
    if (master == nullptr) return false;
    // The monitoring stage always exists, so the MONO control has a stable model target.
    const auto stageState = te::createValueTree(te::IDs::PLUGIN, te::IDs::type, masterMono::xmlTypeName);
    if (auto stage = edit->getPluginCache().createNewPlugin(stageState))
    {
        stage->initialiseFully();
        master->pluginList.insertPlugin(stage, masterMonoIndex(*master), nullptr);
    }
    // Every channel that fed the hardware directly now feeds the master. Channels with an explicit
    // interface output, an explicit bus route or a legacy MIDI route keep that route untouched.
    for (auto* track : channelTracks(*edit))
    {
        if (track == master || track->getOutput().getDestinationTrack() != nullptr) continue;
        const auto savedName = track->getOutput().state.getChildWithName(te::IDs::DEVICE)
            .getProperty(te::IDs::name).toString();
        // A default output belongs to the master now. A saved "track N" route that no longer
        // resolves was aimed at the master this document is missing, so it returns to it too.
        if (track->getOutput().usesDefaultAudioOut() || savedName.startsWith("track "))
            routeToMainOutput(*track);
    }
    masterCreated = true;
    modified = true;
    return true;
}
void ProjectSession::routeToMainOutput(te::AudioTrack& track)
{
    auto* master = resolveTrack(masterTrackIdentity());
    if (master != nullptr && master != &track)
    {
        track.getOutput().setOutputToTrack(master);
        track.getOutput().updateOutput();
        rememberOutputTrack(track, master);
        return;
    }
    track.getOutput().setOutputToDefaultDevice(false);
    track.getOutput().updateOutput();
    rememberOutputTrack(track, nullptr);
}
void ProjectSession::rememberOutputTrack(te::AudioTrack& track, te::AudioTrack* destination)
{
    // Recorded with the undo manager so the route's intent undoes with the route itself.
    auto& history = edit->getUndoManager();
    if (destination != nullptr)
        track.state.setProperty(outputTrack::property, destination->state[te::IDs::id].toString(), &history);
    else
        track.state.removeProperty(outputTrack::property, &history);
}
void ProjectSession::reconcileRouting()
{
    if (edit == nullptr) return;
    const auto tracks = channelTracks(*edit);
    for (auto* track : tracks)
    {
        const auto id = track->state[outputTrack::property].toString();
        if (id.isEmpty()) continue;
        te::AudioTrack* destination = nullptr;
        for (auto* candidate : tracks)
            if (candidate->state[te::IDs::id].toString() == id) destination = candidate;
        // Only a saved channel route is re-resolved. An explicit interface output keeps whatever
        // the composer or an older document chose for it.
        const auto savedName = track->getOutput().state.getChildWithName(te::IDs::DEVICE)
            .getProperty(te::IDs::name).toString();
        if (!savedName.startsWith("track ")) continue;
        // A vanished destination stays unresolved instead of being re-pointed somewhere else.
        if (destination == nullptr || destination == track) continue;
        if (track->getOutput().getDestinationTrack() == destination) continue;
        if (auto device = track->getOutput().state.getOrCreateChildWithName(te::IDs::DEVICE, nullptr); device.isValid())
            device.setProperty(te::IDs::name, "track " + juce::String(destination->getAudioTrackNumber()), nullptr);
        track->getOutput().updateOutput();
    }
}
bool ProjectSession::masterMono() const
{
    auto* track = resolveTrack(masterTrackIdentity());
    auto* stage = track != nullptr ? findMasterMono(*track) : nullptr;
    return stage != nullptr && stage->isMono();
}
juce::Result ProjectSession::setMasterMono(bool shouldBeMono)
{
    auto* track = resolveTrack(masterTrackIdentity());
    if (track == nullptr) return juce::Result::fail("This document has no master track.");
    auto* stage = findMasterMono(*track);
    if (stage != nullptr && stage->isMono() == shouldBeMono) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    if (!channelGesture) history.beginNewTransaction("Master mono");
    if (stage == nullptr)
    {
        const auto stageState = te::createValueTree(te::IDs::PLUGIN, te::IDs::type, masterMono::xmlTypeName);
        auto plugin = edit->getPluginCache().createNewPlugin(stageState);
        if (plugin == nullptr) return juce::Result::fail("Master mono stage could not be created.");
        plugin->initialiseFully();
        track->pluginList.insertPlugin(plugin, masterMonoIndex(*track), nullptr);
        stage = findMasterMono(*track);
        if (stage == nullptr) return juce::Result::fail("Master mono stage could not be created.");
    }
    stage->setMono(shouldBeMono);
    if (!channelGesture) history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}
ProjectSession::TrackRole ProjectSession::role(const juce::ValueTree& identity) const
{
    if (auto* track = channelOf(identity)) return trackRole::read(track->state);
    return TrackRole::hybrid;
}
bool ProjectSession::canHoldParts(const juce::ValueTree& identity) const
{
    auto* track = resolveTrack(identity);
    return track != nullptr && trackRole::acceptsClips(trackRole::read(track->state));
}
bool ProjectSession::canAcceptMidiParts(const juce::ValueTree& identity) const
{
    auto* track = resolveTrack(identity);
    return track != nullptr && trackKind::isMidi(track->state);
}
std::vector<juce::ValueTree> ProjectSession::fxTracks() const
{
    std::vector<juce::ValueTree> result;
    for (auto* track : channelTracks(*edit))
        if (trackRole::read(track->state) == TrackRole::fx) result.push_back(track->state);
    return result;
}
std::vector<juce::ValueTree> ProjectSession::busTracks() const
{
    std::vector<juce::ValueTree> result;
    for (auto* track : channelTracks(*edit))
        if (trackRole::read(track->state) == TrackRole::bus) result.push_back(track->state);
    return result;
}
std::vector<ProjectSession::FxBus> ProjectSession::fxBuses() const
{
    std::vector<FxBus> result;
    for (auto* track : channelTracks(*edit))
        if (const auto kind = trackRole::read(track->state); kind == TrackRole::fx || kind == TrackRole::bus)
            if (auto* ret = findAuxReturn(*track))
                result.push_back({ auxBusOf(*ret), track->state, track->getName() });
    return result;
}
std::vector<ProjectSession::FxBus> ProjectSession::sendDestinations(const juce::ValueTree& identity) const
{
    std::vector<FxBus> result;
    auto* source = resolveTrack(identity);
    if (source == nullptr || !trackRole::acceptsSends(trackRole::read(source->state))) return result;
    for (const auto& entry : fxBuses())
        if (auto* destination = resolveTrack(entry.track); destination != nullptr && !routingWouldCycle(*source, *destination))
            result.push_back(entry);
    return result;
}
double ProjectSession::trackGainDb(const juce::ValueTree& identity) const
{
    auto* track = resolveTrack(identity);
    auto* fader = track != nullptr ? track->getVolumePlugin() : nullptr;
    return fader != nullptr ? static_cast<double>(fader->getVolumeDb()) : 0.0;
}
juce::Result ProjectSession::setTrackGainDb(const juce::ValueTree& identity, double db)
{
    auto* track = resolveTrack(identity);
    auto* fader = track != nullptr ? track->getVolumePlugin() : nullptr;
    if (fader == nullptr) return juce::Result::fail("Track no longer exists.");
    if (!std::isfinite(db) || db < -100.0 || db > 24.0)
        return juce::Result::fail("Track gain must be between -100 and +24 dB.");
    const auto previous = static_cast<double>(fader->getVolumeDb());
    if (std::abs(previous - db) < 0.0005) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    // A drag is one gesture: nested transactions would split it into many undo steps.
    if (!channelGesture) history.beginNewTransaction("Track gain");
    history.perform(new FaderAction(fader, FaderAction::Mode::gain, previous, db));
    if (!channelGesture) history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}
double ProjectSession::trackPan(const juce::ValueTree& identity) const
{
    auto* track = resolveTrack(identity);
    auto* fader = track != nullptr ? track->getVolumePlugin() : nullptr;
    return fader != nullptr ? static_cast<double>(fader->getPan()) : 0.0;
}
double ProjectSession::channelValue(ChannelParameter parameter, const juce::ValueTree& identity) const
{
    if (parameter == ChannelParameter::gain) return trackGainDb(identity);
    if (parameter == ChannelParameter::pan) return trackPan(identity);
    if (parameter == ChannelParameter::width) return trackWidth(identity);
    return inputTrimDb(identity);
}
juce::Result ProjectSession::offsetChannels(ChannelParameter parameter,
                                            const std::vector<std::pair<juce::ValueTree, double>>& origins, double delta)
{
    const auto [low, high] = parameter == ChannelParameter::gain ? std::pair { faderMinimumDb, faderMaximumDb }
                           : parameter == ChannelParameter::pan ? std::pair { -1.0, 1.0 }
                           : parameter == ChannelParameter::width ? std::pair { minimumWidth, maximumWidth }
                           : std::pair { trimMinimumDb, trimMaximumDb };
    const bool own = !channelGesture;
    if (own) beginChannelGesture("Gang channels");
    auto result = juce::Result::ok();
    for (const auto& [track, origin] : origins)
    {
        const auto value = std::clamp(origin + delta, low, high);
        const auto step = parameter == ChannelParameter::gain ? setTrackGainDb(track, value)
                        : parameter == ChannelParameter::pan ? setTrackPan(track, value)
                        : parameter == ChannelParameter::width ? setTrackWidth(track, value)
                        : setInputTrimDb(track, value);
        if (step.failed()) result = step;
    }
    if (own) endChannelGesture();
    return result;
}
juce::Result ProjectSession::setTrackPan(const juce::ValueTree& identity, double pan)
{
    auto* track = resolveTrack(identity);
    auto* fader = track != nullptr ? track->getVolumePlugin() : nullptr;
    if (fader == nullptr) return juce::Result::fail("Track no longer exists.");
    if (!std::isfinite(pan) || pan < -1.0 || pan > 1.0)
        return juce::Result::fail("Track pan must be between hard left and hard right.");
    const auto previous = static_cast<double>(fader->getPan());
    if (std::abs(previous - pan) < 0.0005) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    if (!channelGesture) history.beginNewTransaction("Track pan");
    history.perform(new FaderAction(fader, FaderAction::Mode::pan, previous, pan));
    if (!channelGesture) history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}
juce::Array<juce::PluginDescription> ProjectSession::effects() const
{
    juce::Array<juce::PluginDescription> result;
    for (const auto& description : engine->getPluginManager().knownPluginList.getTypes())
        if (!description.isInstrument && (description.pluginFormatName == "VST3" || description.pluginFormatName == "AudioUnit"))
            result.add(description);
    return result;
}
namespace
{
// Serial effect inserts are every hosted external plugin that is not the hybrid VI slot, plus
// the D59 racks, which sit in the same serial block.
std::vector<te::Plugin*> effectPlugins(te::AudioTrack& track)
{
    std::vector<te::Plugin*> result;
    for (auto* plugin : track.pluginList)
    {
        if (auto* external = dynamic_cast<te::ExternalPlugin*>(plugin))
        {
            if (!static_cast<bool>(external->state["composerInstrument"])) result.push_back(external);
        }
        else if (auto* rack = dynamic_cast<te::RackInstance*>(plugin); rack != nullptr && !static_cast<bool>(rack->state["composerInstrument"]))
            result.push_back(plugin);
    }
    return result;
}
bool missingPlugin(te::Plugin& plugin)
{
    auto* external = dynamic_cast<te::ExternalPlugin*>(&plugin);
    // D81: a frozen track's plugins are unloaded on purpose.
    return external != nullptr && external->isProcessingEnabled() && external->isMissing();
}
}
// Shared with ProjectSessionRacks.cpp, which reports each rack's insert slot.
std::vector<te::Plugin*> serialInserts(te::AudioTrack& track) { return effectPlugins(track); }
te::RackInstance* instrumentRackOf(te::AudioTrack& track)
{
    for (auto* plugin : track.pluginList)
        if (auto* rack = dynamic_cast<te::RackInstance*>(plugin); rack != nullptr && static_cast<bool>(rack->state["composerInstrument"]))
            return rack;
    return nullptr;
}
juce::StringArray ProjectSession::effectNames(const juce::ValueTree& identity) const
{
    juce::StringArray names;
    if (auto* track = resolveTrack(identity))
        for (auto* plugin : effectPlugins(*track))
            names.add(plugin->getName() + (missingPlugin(*plugin) ? " (missing)" : ""));
    return names;
}
juce::Result ProjectSession::loadEffect(const juce::PluginDescription& description, const juce::ValueTree& identity,
                                         int beforeSlot)
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return juce::Result::fail("Track no longer exists.");
    if (beforeSlot >= 0 && insertFrozen(identity, beforeSlot)) return juce::Result::fail(frozenMessage); // D81: live inserts only
    if (trackDisabled(track->state)) return juce::Result::fail(trackDisable::message); // D83
    if (description.isInstrument || (description.pluginFormatName != "VST3" && description.pluginFormatName != "AudioUnit"))
        return juce::Result::fail("Choose a VST3 or Audio Unit audio effect.");
    const auto existing = effectPlugins(*track);
    if (beforeSlot < -1 || beforeSlot > static_cast<int>(existing.size()))
        return juce::Result::fail("The insert slot no longer exists.");
    // Loading keeps the transport running; Tracktion rebuilds the graph around the new insert.
    engine->getPluginManager().knownPluginList.addType(description);
    auto plugin = edit->getPluginCache().createNewPlugin(te::ExternalPlugin::xmlTypeName, description);
    if (plugin == nullptr) return juce::Result::fail("Effect creation failed; the previous chain is retained.");
    // Serial inserts sit before the fader, so the trim, the meter and the sends see the processed
    // signal. The insertion index is a plugin position, not a list-state child index.
    int index = faderPluginIndex(*track);
    if (beforeSlot >= 0 && beforeSlot < static_cast<int>(existing.size()))
        index = pluginListIndex(track->pluginList, *existing[static_cast<size_t>(beforeSlot)]);
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Load audio effect");
    plugin->initialiseFully();
    track->pluginList.insertPlugin(plugin, index < 0 ? track->pluginList.size() : index, nullptr);
    modified = true;
    showOnLoad(*plugin);
    return juce::Result::ok();
}
juce::Result ProjectSession::addRack(const juce::ValueTree& identity)
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return juce::Result::fail("Track no longer exists.");
    if (trackDisabled(track->state)) return juce::Result::fail(trackDisable::message); // D83
    stop();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("New rack");
    auto type = createRackType(*edit, "Rack " + juce::String(edit->getRackList().size() + 1), true, newRackMacros);
    if (type == nullptr) return juce::Result::fail("The rack could not be created.");
    auto plugin = edit->getPluginCache().createNewPlugin(te::RackInstance::create(*type));
    if (plugin == nullptr) { history.undoCurrentTransactionOnly(); return juce::Result::fail("The rack could not be created."); }
    const int index = faderPluginIndex(*track);
    track->pluginList.insertPlugin(plugin, index < 0 ? track->pluginList.size() : index, nullptr);
    modified = true;
    return juce::Result::ok();
}
// D59.3a: the instrument rack sits where an instrument would, at the head of the chain.
juce::Result ProjectSession::addInstrumentRack(const juce::ValueTree& identity)
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return juce::Result::fail("Track no longer exists.");
    if (trackDisabled(track->state)) return juce::Result::fail(trackDisable::message); // D83
    if (!trackKind::isMidi(track->state))
        return juce::Result::fail(trackKind::isAudio(track->state) ? trackKind::instrumentRefusal
                                                                  : "Routing channels and the master host audio effects, not instruments.");
    if (instrumentSlot(track) != nullptr)
        return juce::Result::fail("The Plugin slot is taken: wrap its instrument in a rack, or remove it first.");
    if (pendingInstrument) return juce::Result::fail("An instrument is still loading.");
    stop();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("New instrument rack");
    auto type = createRackType(*edit, "Instrument Rack " + juce::String(edit->getRackList().size() + 1), true, newRackMacros);
    auto plugin = type != nullptr ? edit->getPluginCache().createNewPlugin(te::RackInstance::create(*type)) : nullptr;
    if (plugin == nullptr) { history.undoCurrentTransactionOnly(); return juce::Result::fail("The rack could not be created."); }
    plugin->state.setProperty("composerInstrument", true, nullptr);
    track->pluginList.insertPlugin(plugin, 0, nullptr);
    if (midiRoute(*track).isNotEmpty()) routeToMainOutput(*track);
    modified = true;
    return juce::Result::ok();
}
// D59.5: a preset or template as a rack of the track, all in one undo step.
juce::Result ProjectSession::loadRackPreset(const juce::ValueTree& identity, const juce::ValueTree& preset, const juce::String& fill,
                                            bool replaceInstrument, juce::String* created, bool inOpenTransaction)
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return juce::Result::fail("Track no longer exists.");
    if (trackDisabled(track->state)) return juce::Result::fail(trackDisable::message); // D83
    const auto source = preset.getChildWithName(te::IDs::RACK);
    if (!preset.hasType(rackPresetType) || !source.isValid()) return juce::Result::fail("This file is not a rack preset.");
    const bool instrumentPreset = presetIsInstrument(preset);
    te::RackInstance* target = nullptr;
    if (fill.isNotEmpty())
    {
        for (auto* plugin : track->pluginList)
            if (auto* instance = dynamic_cast<te::RackInstance*>(plugin); instance != nullptr && instance->type->itemID.toString() == fill)
                target = instance;
        if (target == nullptr) return juce::Result::fail("The rack no longer exists.");
        if (!rackIsEmpty(fill)) return juce::Result::fail("Only an empty rack takes a preset; this one has nodes.");
        if (static_cast<bool>(target->state["composerInstrument"]) != instrumentPreset)
            return juce::Result::fail(instrumentPreset ? "An instrument preset fills an instrument rack, in the Plugin slot."
                                                       : "An effect preset fills an insert rack, not the Plugin slot.");
    }
    else if (instrumentPreset)
    {
        if (!trackKind::isMidi(track->state))
            return juce::Result::fail(trackKind::isAudio(track->state) ? trackKind::instrumentRefusal
                                                                      : "Routing channels and the master host audio effects, not instruments.");
        if (instrumentSlot(track) != nullptr && !replaceInstrument)
            return juce::Result::fail("The Plugin slot is taken by " + instrumentName(identity) + ".");
    }
    if (pendingInstrument && instrumentPreset) return juce::Result::fail("An instrument is still loading.");
    const auto removed = target != nullptr ? target->state
        : instrumentPreset && replaceInstrument && instrumentRackOf(*track) != nullptr ? instrumentRackOf(*track)->state : juce::ValueTree();
    if (articulation::count(track->state, edit->state, removed) + articulation::count(source, source) > 1)
        return juce::Result::fail(articulation::occupiedMessage);
    stop();
    auto& history = edit->getUndoManager();
    if (!inOpenTransaction) history.beginNewTransaction("Load rack preset");
    auto type = edit->getRackList().addRackTypeFrom(remappedRackTree(*edit, source));
    auto plugin = type != nullptr ? edit->getPluginCache().createNewPlugin(te::RackInstance::create(*type)) : nullptr;
    if (plugin == nullptr) { history.undoCurrentTransactionOnly(); return juce::Result::fail("The preset could not be loaded."); }
    if (instrumentPreset) plugin->state.setProperty("composerInstrument", true, nullptr);
    int index = -1;
    if (target != nullptr)
    {
        index = pluginListIndex(track->pluginList, *target);
        removeRack(*edit, *target);
    }
    else if (instrumentPreset)
    {
        if (auto* rack = instrumentRackOf(*track)) removeRack(*edit, *rack);
        else if (auto* old = instrument(track)) { old->windowState->closeWindowExplicitly(); old->deleteFromParent(); }
        index = 0;
    }
    else index = faderPluginIndex(*track);
    track->pluginList.insertPlugin(plugin, index < 0 ? track->pluginList.size() : index, nullptr);
    if (instrumentPreset && target == nullptr && midiRoute(*track).isNotEmpty()) routeToMainOutput(*track);
    pruneSidechains();
    history.beginNewTransaction();
    if (created) *created = type->itemID.toString();
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::wrapInstrumentInRack(const juce::ValueTree& identity)
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return juce::Result::fail("Track no longer exists.");
    te::Plugin::Ptr plugin = instrument(track);
    if (plugin == nullptr) return juce::Result::fail("Load an instrument in the Plugin slot first.");
    if (pendingInstrument) return juce::Result::fail("An instrument is still loading.");
    stop();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Wrap instrument in rack");
    const int index = pluginListIndex(track->pluginList, *plugin);
    auto type = createRackType(*edit, plugin->getName() + " Rack", false, newRackMacros);
    if (type == nullptr) { history.undoCurrentTransactionOnly(); return juce::Result::fail("The rack could not be created."); }
    // The same instance moves into the rack: its state, sound and window stay as they were.
    if (!addToInstrumentRack(*type, *plugin)) { history.undoCurrentTransactionOnly(); return juce::Result::fail("This instrument cannot live in a rack."); }
    auto rack = edit->getPluginCache().createNewPlugin(te::RackInstance::create(*type));
    if (rack == nullptr) { history.undoCurrentTransactionOnly(); return juce::Result::fail("The rack could not be created."); }
    rack->state.setProperty("composerInstrument", true, nullptr);
    track->pluginList.insertPlugin(rack, std::max(0, index), nullptr);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}
juce::String ProjectSession::instrumentRack(const juce::ValueTree& identity) const
{
    auto* track = resolveTrack(identity);
    auto* rack = track != nullptr ? instrumentRackOf(*track) : nullptr;
    return rack != nullptr ? rack->type->itemID.toString() : juce::String();
}
juce::String ProjectSession::rackAtSlot(int slot, const juce::ValueTree& identity) const
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return {};
    const auto plugins = effectPlugins(*track);
    if (!juce::isPositiveAndBelow(slot, static_cast<int>(plugins.size()))) return {};
    auto* rack = dynamic_cast<te::RackInstance*>(plugins[static_cast<size_t>(slot)]);
    return rack != nullptr ? rack->type->itemID.toString() : juce::String();
}
juce::Result ProjectSession::showEffectEditor(int slot, const juce::ValueTree& identity)
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return juce::Result::fail("Track no longer exists.");
    auto plugins = effectPlugins(*track);
    if (slot < 0 || slot >= static_cast<int>(plugins.size())) return juce::Result::fail("Effect slot no longer exists.");
    auto* plugin = plugins[static_cast<size_t>(slot)];
    if (dynamic_cast<te::RackInstance*>(plugin) != nullptr) return juce::Result::fail("A rack is edited in the FX Racks tab.");
    if (trackDisabled(track->state)) return juce::Result::fail(trackDisable::message); // D83
    auto* external = dynamic_cast<te::ExternalPlugin*>(plugin);
    if (external != nullptr && external->isDisabled())
        return juce::Result::fail(quarantineMessage(external->getName(), quarantine->reason(external->getIdentifierString())));
    if (external == nullptr || !external->getAudioPluginInstance()) return juce::Result::fail("Effect unavailable. Scan plugins and load it again.");
    plugin->showWindowExplicitly();
    return juce::Result::ok();
}
juce::Result ProjectSession::removeEffect(int slot, const juce::ValueTree& identity){
    auto* track = resolveTrack(identity);
    if (track == nullptr) return juce::Result::fail("Track no longer exists.");
    if (insertFrozen(identity, slot)) return juce::Result::fail(frozenMessage); // D81
    auto plugins = effectPlugins(*track);
    if (slot < 0 || slot >= static_cast<int>(plugins.size())) return juce::Result::fail("Effect slot no longer exists.");
    stop();
    edit->getUndoManager().beginNewTransaction("Remove audio effect");
    auto* plugin = plugins[static_cast<size_t>(slot)];
    plugin->windowState->closeWindowExplicitly();
    // The rack's definition goes with its one instance; undo restores both.
    if (auto* rack = dynamic_cast<te::RackInstance*>(plugin)) removeRack(*edit, *rack);
    else plugin->deleteFromParent();
    pruneSidechains();
    modified = true;
    return juce::Result::ok();
}
bool ProjectSession::effectBypassed(int slot, const juce::ValueTree& identity) const
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return false;
    auto plugins = effectPlugins(*track);
    if (slot < 0 || slot >= static_cast<int>(plugins.size())) return false;
    return !plugins[static_cast<size_t>(slot)]->isEnabled();
}
bool ProjectSession::instrumentBypassed(const juce::ValueTree& identity) const
{
    auto* track = resolveTrack(identity);
    auto* plugin = track != nullptr ? instrumentSlot(track) : nullptr;
    return plugin != nullptr && !plugin->isEnabled();
}
juce::Result ProjectSession::setInstrumentBypassed(const juce::ValueTree& identity, bool bypassed)
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return juce::Result::fail("Track no longer exists.");
    auto* plugin = instrumentSlot(track);
    if (plugin == nullptr) return juce::Result::fail("No instrument is loaded on this channel.");
    if (!plugin->canBeDisabled()) return juce::Result::fail("This instrument cannot be bypassed.");
    if (plugin->isEnabled() == !bypassed) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(bypassed ? "Bypass instrument" : "Enable instrument");
    plugin->setEnabled(!bypassed);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::setEffectBypassed(int slot, const juce::ValueTree& identity, bool bypassed)
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return juce::Result::fail("Track no longer exists.");
    if (insertFrozen(identity, slot)) return juce::Result::fail(frozenMessage); // D81
    auto plugins = effectPlugins(*track);
    if (slot < 0 || slot >= static_cast<int>(plugins.size())) return juce::Result::fail("Effect slot no longer exists.");
    auto* plugin = plugins[static_cast<size_t>(slot)];
    if (!plugin->canBeDisabled()) return juce::Result::fail("This insert cannot be bypassed.");
    if (plugin->isEnabled() == !bypassed) return juce::Result::ok();
    // Plugin::setEnabled writes an undoable state property, so one transaction covers the toggle.
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(bypassed ? "Bypass audio effect" : "Enable audio effect");
    plugin->setEnabled(!bypassed);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::moveEffect(int slot, const juce::ValueTree& identity, int delta)
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return juce::Result::fail("Track no longer exists.");
    if (insertFrozen(identity, slot) || insertFrozen(identity, slot + delta)) return juce::Result::fail(frozenMessage); // D81
    if (delta != -1 && delta != 1) return juce::Result::fail("Effects move one position at a time.");
    auto plugins = effectPlugins(*track);
    const int target = slot + delta;
    if (slot < 0 || slot >= static_cast<int>(plugins.size())) return juce::Result::fail("Effect slot no longer exists.");
    if (target < 0 || target >= static_cast<int>(plugins.size())) return juce::Result::fail("The insert is already at the end of the chain.");
    auto& state = track->pluginList.state;
    const int from = state.indexOf(plugins[static_cast<size_t>(slot)]->state);
    const int to = state.indexOf(plugins[static_cast<size_t>(target)]->state);
    if (from < 0 || to < 0) return juce::Result::fail("Effect slot no longer exists.");
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Reorder audio effect");
    state.moveChild(from, to, &history);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}
double ProjectSession::inputTrimDb(const juce::ValueTree& identity) const
{
    auto* track = resolveTrack(identity);
    auto* trim = track != nullptr ? findInputTrim(*track) : nullptr;
    return trim != nullptr ? trim->getTrimDb() : 0.0;
}
bool ProjectSession::hasInputTrimStage(const juce::ValueTree& identity) const
{
    auto* track = resolveTrack(identity);
    return track != nullptr && findInputTrim(*track) != nullptr;
}
juce::Result ProjectSession::setInputTrimDb(const juce::ValueTree& identity, double db)
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return juce::Result::fail("Track no longer exists.");
    if (trackFrozen(identity)) return juce::Result::fail(frozenMessage); // D81: the trim is before every freeze point
    if (!std::isfinite(db) || db < trimMinimumDb || db > trimMaximumDb)
        return juce::Result::fail("Input trim must be between -24 and +24 dB.");
    auto* trim = findInputTrim(*track);
    if (trim != nullptr && std::abs(trim->getTrimDb() - db) < 0.0005) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    // Creating the stage and setting it belong to one gesture, so one undo removes both.
    if (!channelGesture) history.beginNewTransaction("Input trim");
    if (trim == nullptr)
    {
        const auto state = te::createValueTree(te::IDs::PLUGIN, te::IDs::type, inputTrim::xmlTypeName);
        auto plugin = edit->getPluginCache().createNewPlugin(state);
        if (plugin == nullptr) return juce::Result::fail("Input trim stage could not be created.");
        const int index = inputTrimIndex(*track);
        plugin->initialiseFully();
        track->pluginList.insertPlugin(plugin, index, nullptr);
        trim = findInputTrim(*track);
        if (trim == nullptr) return juce::Result::fail("Input trim stage could not be created.");
    }
    trim->setTrimDb(db);
    if (!channelGesture) history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}
double ProjectSession::trackWidth(const juce::ValueTree& identity) const
{
    auto* track = resolveTrack(identity);
    auto* stage = track != nullptr ? findWidthStage(*track) : nullptr;
    return stage != nullptr ? stage->getWidth() : 1.0;
}
bool ProjectSession::hasWidthStage(const juce::ValueTree& identity) const
{
    auto* track = resolveTrack(identity);
    return track != nullptr && findWidthStage(*track) != nullptr;
}
// D61: the width and mute stages are created on first use (a value, or a lane), in the caller's
// transaction. Shared with ProjectSessionAutomation.cpp.
stereoWidth::StereoWidthPlugin* ensureWidthStage(te::AudioTrack& track)
{
    if (auto* stage = findWidthStage(track)) return stage;
    const auto state = te::createValueTree(te::IDs::PLUGIN, te::IDs::type, stereoWidth::xmlTypeName);
    auto plugin = track.edit.getPluginCache().createNewPlugin(state);
    if (plugin == nullptr) return nullptr;
    const int index = widthStageIndex(track);
    plugin->initialiseFully();
    track.pluginList.insertPlugin(plugin, index, nullptr);
    return findWidthStage(track);
}
channelMute::ChannelMutePlugin* findMuteStage(te::AudioTrack& track)
{
    for (auto* plugin : track.pluginList)
        if (auto* stage = dynamic_cast<channelMute::ChannelMutePlugin*>(plugin)) return stage;
    return nullptr;
}
// Right after the fader: post-fader sends and the meter go silent with it.
channelMute::ChannelMutePlugin* ensureMuteStage(te::AudioTrack& track)
{
    if (auto* stage = findMuteStage(track)) return stage;
    const int fader = faderPluginIndex(track);
    if (fader < 0) return nullptr;
    const auto state = te::createValueTree(te::IDs::PLUGIN, te::IDs::type, channelMute::xmlTypeName);
    auto plugin = track.edit.getPluginCache().createNewPlugin(state);
    if (plugin == nullptr) return nullptr;
    plugin->initialiseFully();
    track.pluginList.insertPlugin(plugin, fader + 1, nullptr);
    return findMuteStage(track);
}
juce::Result ProjectSession::setTrackWidth(const juce::ValueTree& identity, double value)
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return juce::Result::fail("Track no longer exists.");
    if (!std::isfinite(value) || value < minimumWidth || value > maximumWidth)
        return juce::Result::fail("Stereo width must be between 0% (mono) and 100% (unchanged).");
    auto* stage = findWidthStage(*track);
    if (stage != nullptr && std::abs(stage->getWidth() - value) < 0.001) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    if (!channelGesture) history.beginNewTransaction("Stereo width");
    if (stage == nullptr) stage = ensureWidthStage(*track);
    if (stage == nullptr) return juce::Result::fail("Stereo width stage could not be created.");
    history.perform(new ParameterAction(stage->widthParameter, static_cast<float>(stage->getWidth()), static_cast<float>(value)));
    if (!channelGesture) history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}
std::vector<ProjectSession::SendInfo> ProjectSession::sends(const juce::ValueTree& identity) const
{
    std::vector<SendInfo> result;
    auto* track = resolveTrack(identity);
    if (track == nullptr) return result;
    const int fader = faderIndex(*track);
    for (auto* plugin : track->pluginList)
    {
        auto* send = dynamic_cast<te::AuxSendPlugin*>(plugin);
        // D58 sidechain feeds are routing plumbing, listed by the plugin's selector instead.
        if (send == nullptr || sidechain::tagged(send->state)) continue;
        SendInfo info;
        info.bus = send->getBusNumber();
        info.levelDb = static_cast<double>(send->getGainDb());
        info.enabled = send->isEnabled();
        const int index = pluginChildIndex(track->pluginList, *send);
        info.preFader = index >= 0 && fader >= 0 && index < fader;
        info.destination = "Unresolved aux bus " + juce::String(info.bus + 1);
        info.resolved = false;
        for (const auto& entry : fxBuses())
            if (entry.bus == info.bus)
            {
                info.destination = entry.name;
                info.resolved = true;
                break;
            }
        result.push_back(info);
    }
    return result;
}
juce::Result ProjectSession::setSend(const juce::ValueTree& identity, int bus, bool enabled, double levelDb, bool preFader)
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return juce::Result::fail("Track no longer exists.");
    if (!trackRole::acceptsSends(trackRole::read(track->state)))
        return juce::Result::fail("An FX return feeds from sends only; it cannot send into another bus.");
    if (!std::isfinite(levelDb) || levelDb < -100.0 || levelDb > 24.0)
        return juce::Result::fail("Send level must be between -100 and +24 dB.");
    te::AudioTrack* destination = nullptr;
    for (const auto& entry : fxBuses())
        if (entry.bus == bus) destination = resolveTrack(entry.track);
    if (destination == nullptr) return juce::Result::fail("The destination of this send is unavailable.");
    auto* send = findAuxSend(*track, bus);
    if (send == nullptr && routingWouldCycle(*track, *destination))
        return juce::Result::fail("That send would create a feedback loop and was rejected.");
    // Creating a send or moving it across the fader restructures the chain; a level or enable
    // change on an existing send is only a parameter edit, so a level knob never halts playback.
    bool structural = send == nullptr;
    if (send != nullptr)
    {
        const int fader = faderIndex(*track);
        const int index = pluginChildIndex(track->pluginList, *send);
        structural = fader >= 0 && index >= 0 && ((index < fader) != preFader);
    }
    if (structural) stop();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Edit aux send");
    if (send == nullptr)
    {
        if (!insertSend(*track, bus, preFader)) return juce::Result::fail("Unable to create the aux send.");
        send = findAuxSend(*track, bus);
    }
    send->setEnabled(enabled);
    send->setGainDb(static_cast<float>(levelDb));
    // Pre/post fader is placement in the serial chain: before or after the VolumeAndPan plugin.
    const int fader = faderIndex(*track);
    const int index = pluginChildIndex(track->pluginList, *send);
    if (fader >= 0 && index >= 0 && ((index < fader) != preFader))
    {
        const int target = preFader ? fader : fader + 1;
        track->pluginList.state.moveChild(index, target > index ? target - 1 : target, &history);
    }
    modified = true;
    return juce::Result::ok();
}
bool ProjectSession::insertSend(te::AudioTrack& track, int bus, bool preFader)
{
    auto plugin = edit->getPluginCache().createNewPlugin(createPluginState(te::AuxSendPlugin::xmlTypeName, bus));
    if (plugin == nullptr) return false;
    const int insertAt = faderPluginIndex(track);
    track.pluginList.insertPlugin(plugin, insertAt < 0 ? track.pluginList.size() : (preFader ? insertAt : insertAt + 1), nullptr);
    auto* send = findAuxSend(track, bus);
    if (send == nullptr) return false;
    send->setGainDb(0.0f);
    send->setEnabled(true);
    return true;
}
juce::Result ProjectSession::removeSend(const juce::ValueTree& identity, int bus)
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return juce::Result::fail("Track no longer exists.");
    auto* send = findAuxSend(*track, bus);
    if (send == nullptr) return juce::Result::ok();
    stop();
    edit->getUndoManager().beginNewTransaction("Remove aux send");
    send->deleteFromParent();
    modified = true;
    return juce::Result::ok();
}
namespace
{
juce::String sidechainId(const te::Plugin& plugin) { return plugin.itemID.toString(); }

bool feedsSidechain(const te::Plugin& send, const juce::String& id)
{
    return send.state[sidechain::property].toString() == id;
}

te::AuxSendPlugin* sidechainSend(te::AudioTrack& track, const juce::String& id)
{
    for (auto* plugin : track.pluginList)
        if (auto* send = dynamic_cast<te::AuxSendPlugin*>(plugin); send != nullptr && feedsSidechain(*send, id))
            return send;
    return nullptr;
}

// A plugin's sidechain input buses as flat input-channel ranges after its main bus. Tracktion's
// own plugins report only channel names, so anything past the stereo main bus is one input.
struct SidechainBus { juce::String name; int offset = 0, channels = 0; };
std::vector<SidechainBus> sidechainBuses(te::Plugin& plugin, int& mainChannels)
{
    std::vector<SidechainBus> result;
    mainChannels = 2;
    if (auto* external = dynamic_cast<te::ExternalPlugin*>(&plugin))
        if (auto* instance = external->getAudioPluginInstance())
        {
            mainChannels = instance->getBusCount(true) > 0 ? instance->getChannelCountOfBus(true, 0) : 0;
            int offset = mainChannels;
            for (int bus = 1; bus < instance->getBusCount(true); ++bus)
                if (const int channels = instance->getChannelCountOfBus(true, bus); channels > 0)
                {
                    result.push_back({ instance->getBus(true, bus)->getName(), offset, channels });
                    offset += channels;
                }
            return result;
        }
    if (const int inputs = plugin.getInputChannelNames().size(); inputs > 2)
        result.push_back({ "Sidechain", 2, inputs - 2 });
    return result;
}

// Wire sources 0-1 are the plugin's own channel, 2-3 the stereo sidechain sum (see
// createSidechainInputNodeForPlugin); a mono bus takes both halves of the pair.
void wireSidechain(te::Plugin& plugin, int input)
{
    int main = 2;
    const auto buses = sidechainBuses(plugin, main);
    while (plugin.getNumWires() > 0)
        if (auto* wire = plugin.getWire(0)) plugin.breakConnection(wire->sourceChannelIndex, wire->destChannelIndex);
    auto* history = plugin.getUndoManager();
    if (main > 0)
    {
        plugin.makeConnection(0, 0, history);
        plugin.makeConnection(1, main > 1 ? 1 : 0, history);
    }
    if (!juce::isPositiveAndBelow(input, static_cast<int>(buses.size()))) return;
    const auto& bus = buses[static_cast<size_t>(input)];
    plugin.makeConnection(2, bus.offset, history);
    plugin.makeConnection(3, bus.channels > 1 ? bus.offset + 1 : bus.offset, history);
}
}
te::Plugin* ProjectSession::findPlugin(const juce::ValueTree& pluginState) const
{
    if (edit == nullptr || !pluginState.isValid()) return nullptr;
    for (auto* track : channelTracks(*edit))
        for (auto* plugin : track->pluginList)
            if (plugin->state == pluginState) return plugin;
    return nullptr;
}
te::AudioTrack* ProjectSession::sidechainBus(const te::Plugin& plugin) const
{
    const auto id = sidechainId(plugin);
    for (auto* track : te::getAudioTracks(*edit))
        if (track->state[sidechain::property].toString() == id) return track;
    return nullptr;
}
void ProjectSession::pruneSidechains()
{
    juce::Array<te::Plugin*> owners;
    for (auto* track : channelTracks(*edit))
        for (auto* plugin : track->pluginList) owners.add(plugin);
    const auto ownerOf = [&](const juce::String& id) -> te::Plugin*
    {
        for (auto* plugin : owners) if (sidechainId(*plugin) == id) return plugin;
        return nullptr;
    };
    std::vector<te::AuxSendPlugin*> doomed;
    juce::Array<te::AudioTrack*> buses;
    for (auto* track : te::getAudioTracks(*edit))
        if (sidechain::tagged(track->state)) buses.add(track);
    for (auto* bus : buses)
    {
        const auto id = bus->state[sidechain::property].toString();
        std::vector<te::AuxSendPlugin*> feeds;
        for (auto* track : channelTracks(*edit))
            if (auto* send = sidechainSend(*track, id)) feeds.push_back(send);
        auto* owner = ownerOf(id);
        if (owner != nullptr && !feeds.empty()) continue;
        doomed.insert(doomed.end(), feeds.begin(), feeds.end());
        if (owner != nullptr && owner->getSidechainSourceID() == bus->itemID) owner->setSidechainSourceID({});
        edit->deleteTrack(bus);
    }
    // Sends whose bus is already gone (a hand-edited or partly restored document).
    for (auto* track : channelTracks(*edit))
        for (auto* plugin : track->pluginList)
            if (auto* send = dynamic_cast<te::AuxSendPlugin*>(plugin); send != nullptr && sidechain::tagged(send->state))
            {
                bool hasBus = false;
                for (auto* bus : te::getAudioTracks(*edit))
                    hasBus = hasBus || (sidechain::tagged(bus->state) && feedsSidechain(*send, bus->state[sidechain::property].toString()));
                if (!hasBus && std::find(doomed.begin(), doomed.end(), send) == doomed.end()) doomed.push_back(send);
            }
    for (auto* send : doomed) send->deleteFromParent();
}
bool ProjectSession::canSidechain(const juce::ValueTree& pluginState) const
{
    auto* plugin = findPlugin(pluginState);
    // D59.4: a rack's sidechain reaches its In node's SC pin.
    return plugin != nullptr && (plugin->canSidechain() || dynamic_cast<te::RackInstance*>(plugin) != nullptr);
}
std::vector<ProjectSession::SidechainSource> ProjectSession::sidechainSources(const juce::ValueTree& pluginState) const
{
    std::vector<SidechainSource> result;
    auto* plugin = findPlugin(pluginState);
    if (plugin == nullptr) return result;
    auto* host = dynamic_cast<te::AudioTrack*>(plugin->getOwnerTrack());
    const auto id = sidechainId(*plugin);
    const auto tracks = channelTracks(*edit);
    // Everything a channel feeds: its output, its FX sends, and the hosts of plugins it sidechains.
    const auto feeds = [&](te::AudioTrack& from)
    {
        std::vector<te::AudioTrack*> next;
        if (auto* destination = dynamic_cast<te::AudioTrack*>(from.getOutput().getDestinationTrack())) next.push_back(destination);
        for (auto* item : from.pluginList)
            if (auto* send = dynamic_cast<te::AuxSendPlugin*>(item))
                for (auto* other : tracks)
                {
                    if (sidechain::tagged(send->state))
                    {
                        for (auto* candidate : other->pluginList)
                            if (feedsSidechain(*send, sidechainId(*candidate))) next.push_back(other);
                    }
                    else if (auto* ret = findAuxReturn(*other); ret != nullptr && auxBusOf(*ret) == send->getBusNumber())
                        next.push_back(other);
                }
        return next;
    };
    const auto reaches = [&](te::AudioTrack& from, te::AudioTrack& target)
    {
        std::vector<te::AudioTrack*> queue { &from };
        std::set<te::AudioTrack*> seen { &from };
        while (!queue.empty())
        {
            auto* current = queue.back();
            queue.pop_back();
            if (current == &target) return true;
            for (auto* next : feeds(*current))
                if (seen.insert(next).second) queue.push_back(next);
        }
        return false;
    };
    for (auto* track : tracks)
    {
        if (trackRole::read(track->state) != TrackRole::hybrid) continue;
        SidechainSource source;
        source.track = track->state;
        source.name = track->getName();
        if (auto* send = sidechainSend(*track, id))
        {
            source.linked = true;
            source.enabled = send->isEnabled();
            const int fader = faderIndex(*track), index = pluginChildIndex(track->pluginList, *send);
            source.preFader = fader >= 0 && index >= 0 && index < fader;
        }
        // A source the plugin's channel already reaches would close an audio loop.
        source.available = host != nullptr && track != host && (source.linked || !reaches(*host, *track));
        result.push_back(source);
    }
    return result;
}
juce::Result ProjectSession::setSidechainSource(const juce::ValueTree& pluginState, const juce::ValueTree& sourceState,
                                                bool linked, bool preFader, bool enabled)
{
    auto* plugin = findPlugin(pluginState);
    if (plugin == nullptr || !canSidechain(pluginState)) return juce::Result::fail("This plugin has no sidechain input.");
    auto* source = resolveTrack(sourceState);
    if (source == nullptr || !sourceState.isValid()) return juce::Result::fail("Track no longer exists.");
    const auto sources = sidechainSources(pluginState);
    const auto entry = std::find_if(sources.begin(), sources.end(), [&](const auto& s) { return s.track == sourceState; });
    if (entry == sources.end()) return juce::Result::fail("Only MIDI and instrument channels can feed a sidechain.");
    if (!entry->available) return juce::Result::fail("That source would create a feedback loop and was rejected.");
    const auto id = sidechainId(*plugin);
    auto* send = sidechainSend(*source, id);
    auto& history = edit->getUndoManager();
    if (!linked)
    {
        if (send == nullptr) return juce::Result::ok();
        stop();
        history.beginNewTransaction("Remove sidechain source");
        send->deleteFromParent();
        pruneSidechains();
        modified = true;
        return juce::Result::ok();
    }
    if (send != nullptr && entry->preFader == preFader && entry->enabled == enabled) return juce::Result::ok();
    stop();
    history.beginNewTransaction(send == nullptr ? "Add sidechain source" : "Edit sidechain source");
    if (auto* rack = dynamic_cast<te::RackInstance*>(plugin); rack != nullptr && rack->type != nullptr) ensureSidechainInputs(*rack->type, true);
    auto* bus = sidechainBus(*plugin);
    if (bus == nullptr)
    {
        const int number = nextFreeAuxBus(*edit);
        auto ret = edit->getPluginCache().createNewPlugin(createPluginState(te::AuxReturnPlugin::xmlTypeName, number));
        if (ret == nullptr) return juce::Result::fail("Unable to create the sidechain bus.");
        juce::ValueTree state(te::IDs::TRACK);
        state.setProperty(te::IDs::name, "Sidechain " + plugin->getName(), nullptr);
        state.setProperty(sidechain::property, id, nullptr);
        // After the master, so no channel's output ordinal shifts.
        bus = dynamic_cast<te::AudioTrack*>(edit->insertTrack(te::TrackInsertPoint::getEndOfTracks(*edit), state, nullptr).get());
        if (bus == nullptr) return juce::Result::fail("Unable to create the sidechain bus.");
        bus->pluginList.insertPlugin(ret, 0, nullptr);
        // Muted: the bus is only a sidechain source, which Tracktion taps before the track mute.
        bus->setMute(true);
        plugin->setSidechainSourceID(bus->itemID);
        wireSidechain(*plugin, 0);
    }
    if (send == nullptr)
    {
        auto* ret = findAuxReturn(*bus);
        if (ret == nullptr) return juce::Result::fail("The sidechain bus is unavailable.");
        auto state = createPluginState(te::AuxSendPlugin::xmlTypeName, auxBusOf(*ret));
        state.setProperty(sidechain::property, id, nullptr);
        auto created = edit->getPluginCache().createNewPlugin(state);
        send = dynamic_cast<te::AuxSendPlugin*>(created.get());
        if (send == nullptr) return juce::Result::fail("Unable to create the sidechain send.");
        const int insertAt = faderPluginIndex(*source);
        source->pluginList.insertPlugin(created, insertAt < 0 ? source->pluginList.size() : (preFader ? insertAt : insertAt + 1), nullptr);
        send->setGainDb(0.0f);
        // Naming its own channel makes Tracktion process the source while muted (a sidechain
        // source); the engine behaviour then lets only this send through the mute.
        send->setSidechainSourceID(source->itemID);
    }
    send->setEnabled(enabled);
    const int fader = faderIndex(*source), index = pluginChildIndex(source->pluginList, *send);
    if (fader >= 0 && index >= 0 && ((index < fader) != preFader))
    {
        const int target = preFader ? fader : fader + 1;
        source->pluginList.state.moveChild(index, target > index ? target - 1 : target, &history);
    }
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::clearSidechain(const juce::ValueTree& pluginState)
{
    auto* plugin = findPlugin(pluginState);
    if (plugin == nullptr) return juce::Result::fail("The plugin no longer exists.");
    if (sidechainBus(*plugin) == nullptr) return juce::Result::ok();
    stop();
    edit->getUndoManager().beginNewTransaction("Clear sidechain");
    for (auto* track : channelTracks(*edit))
        if (auto* send = sidechainSend(*track, sidechainId(*plugin))) send->deleteFromParent();
    pruneSidechains();
    modified = true;
    return juce::Result::ok();
}
bool ProjectSession::hasSidechainSources(const juce::ValueTree& pluginState) const
{
    auto* plugin = findPlugin(pluginState);
    return plugin != nullptr && sidechainBus(*plugin) != nullptr;
}
bool ProjectSession::sidechainOn(const juce::ValueTree& pluginState) const
{
    auto* plugin = findPlugin(pluginState);
    auto* bus = plugin != nullptr ? sidechainBus(*plugin) : nullptr;
    return bus != nullptr && plugin->getSidechainSourceID() == bus->itemID;
}
juce::Result ProjectSession::setSidechainOn(const juce::ValueTree& pluginState, bool on)
{
    auto* plugin = findPlugin(pluginState);
    auto* bus = plugin != nullptr ? sidechainBus(*plugin) : nullptr;
    if (bus == nullptr) return juce::Result::fail("Add a sidechain source first.");
    if (sidechainOn(pluginState) == on) return juce::Result::ok();
    stop();
    edit->getUndoManager().beginNewTransaction(on ? "Sidechain on" : "Sidechain off");
    plugin->setSidechainSourceID(on ? bus->itemID : te::EditItemID());
    modified = true;
    return juce::Result::ok();
}
juce::StringArray ProjectSession::sidechainInputs(const juce::ValueTree& pluginState) const
{
    juce::StringArray names;
    int main = 2;
    if (auto* plugin = findPlugin(pluginState))
        for (const auto& bus : sidechainBuses(*plugin, main)) names.add(bus.name);
    return names;
}
int ProjectSession::sidechainInput(const juce::ValueTree& pluginState) const
{
    auto* plugin = findPlugin(pluginState);
    if (plugin == nullptr) return 0;
    int main = 2;
    const auto buses = sidechainBuses(*plugin, main);
    for (int i = 0; i < plugin->getNumWires(); ++i)
        if (auto* wire = plugin->getWire(i); wire != nullptr && wire->sourceChannelIndex == 2)
            for (size_t bus = 0; bus < buses.size(); ++bus)
                if (wire->destChannelIndex >= buses[bus].offset && wire->destChannelIndex < buses[bus].offset + buses[bus].channels)
                    return static_cast<int>(bus);
    return 0;
}
juce::Result ProjectSession::setSidechainInput(const juce::ValueTree& pluginState, int input)
{
    auto* plugin = findPlugin(pluginState);
    if (plugin == nullptr) return juce::Result::fail("The plugin no longer exists.");
    if (!juce::isPositiveAndBelow(input, sidechainInputs(pluginState).size()))
        return juce::Result::fail("The plugin has no such sidechain input.");
    if (input == sidechainInput(pluginState) && plugin->getNumWires() > 0) return juce::Result::ok();
    stop();
    edit->getUndoManager().beginNewTransaction("Sidechain input");
    wireSidechain(*plugin, input);
    modified = true;
    return juce::Result::ok();
}
juce::ValueTree ProjectSession::effectPluginState(int slot, const juce::ValueTree& identity) const
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return {};
    const auto plugins = effectPlugins(*track);
    return juce::isPositiveAndBelow(slot, static_cast<int>(plugins.size())) ? plugins[static_cast<size_t>(slot)]->state : juce::ValueTree();
}
juce::StringArray ProjectSession::effectSidechainSources(int slot, const juce::ValueTree& identity) const
{
    juce::StringArray names;
    const auto plugin = effectPluginState(slot, identity);
    if (!sidechainOn(plugin)) return names;
    for (const auto& source : sidechainSources(plugin))
        if (source.linked && source.enabled) names.add(source.name);
    return names;
}
std::vector<juce::ValueTree> ProjectSession::busDestinations(const juce::ValueTree& identity) const
{
    std::vector<juce::ValueTree> result;
    auto* source = resolveTrack(identity);
    if (source == nullptr) return result;
    for (auto* other : channelTracks(*edit))
        if (trackRole::read(other->state) == TrackRole::bus && !routingWouldCycle(*source, *other))
            result.push_back(other->state);
    return result;
}
juce::ValueTree ProjectSession::trackOutputDestination(const juce::ValueTree& identity) const
{
    auto* source = resolveTrack(identity);
    if (source == nullptr) return {};
    if (auto* destination = source->getOutput().getDestinationTrack()) return destination->state;
    return {};
}
juce::Result ProjectSession::setTrackOutput(const juce::ValueTree& identity, const juce::ValueTree& bus)
{
    auto* source = resolveTrack(identity);
    auto* destination = resolveTrack(bus);
    if (source == nullptr) return juce::Result::fail("Track no longer exists.");
    const auto destinationRole = destination != nullptr ? trackRole::read(destination->state) : TrackRole::hybrid;
    if (destination == nullptr
        || (destinationRole != TrackRole::bus && destinationRole != TrackRole::master))
        return juce::Result::fail("Choose an existing bus or the master as the output destination.");
    if (routingWouldCycle(*source, *destination))
        return juce::Result::fail("That route would create a feedback loop and was rejected.");
    stop();
    edit->getUndoManager().beginNewTransaction("Route track to bus");
    routeOutputTo(*source, *destination);
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::resetTrackOutput(const juce::ValueTree& identity)
{
    auto* source = resolveTrack(identity);
    if (source == nullptr) return juce::Result::fail("Track no longer exists.");
    stop();
    edit->getUndoManager().beginNewTransaction("Reset track output");
    // D29: the master is the default destination. Only the master itself, or a document without
    // one, falls back to the hardware output.
    routeToMainOutput(*source);
    modified = true;
    return juce::Result::ok();
}
bool ProjectSession::trackOutputUnresolved(const juce::ValueTree& identity) const
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return false;
    return track->getOutput().getOutputDeviceID().startsWith("track ")
        && track->getOutput().getDestinationTrack() == nullptr;
}
juce::StringArray ProjectSession::incomingRoutingSources(const juce::ValueTree& identity) const
{
    juce::StringArray sources;
    auto* target = resolveTrack(identity);
    if (target == nullptr) return sources;
    const auto targetRole = trackRole::read(target->state);
    if (targetRole == TrackRole::bus)
        for (auto* other : channelTracks(*edit))
            if (other != target && other->getOutput().getDestinationTrack() == target)
                sources.add(other->getName());
    if (targetRole == TrackRole::fx || targetRole == TrackRole::bus)
        if (auto* ret = findAuxReturn(*target))
            for (auto* other : channelTracks(*edit))
                if (other != target && findAuxSend(*other, auxBusOf(*ret)) != nullptr)
                    sources.addIfNotAlreadyThere(other->getName());
    return sources;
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
juce::Result ProjectSession::addPart(int trackIndex, double start, double length)
{
    const auto tracks = channelTracks(*edit);
    if (trackIndex < 0 || trackIndex >= tracks.size() || !validPartRange(*edit, start, length))
        return juce::Result::fail("Invalid track, part start or length.");
    if (static_cast<bool>(tracks[trackIndex]->state["composerFrozen"])) return juce::Result::fail(frozenMessage); // D81
    if (!trackRole::acceptsClips(trackRole::read(tracks[trackIndex]->state)))
        return juce::Result::fail("Routing channels and the master cannot hold MIDI or audio parts.");
    if (trackKind::isAudio(tracks[trackIndex]->state)) return juce::Result::fail(trackKind::midiPartRefusal);
    edit->getUndoManager().beginNewTransaction("New MIDI part");
    auto added = te::insertMIDIClip(*tracks[trackIndex], "Part " + juce::String(static_cast<int>(parts().size()) + 1),
        edit->tempoSequence.toTime(te::BeatRange { te::BeatPosition::fromBeats(start), te::BeatPosition::fromBeats(start + length) }));
    if (!added) return juce::Result::fail("Could not create the part.");
    clip = added;
    setActiveTrack(clip->getTrack()->state);
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::addParts(const std::vector<PartSpec>& specs)
{
    const auto tracks = channelTracks(*edit);
    if (specs.empty()) return juce::Result::ok();
    // Validate the whole stroke before touching the model, so a paint never leaves half a run.
    for (const auto& spec : specs)
    {
        if (spec.track < 0 || spec.track >= tracks.size() || !validPartRange(*edit, spec.start, spec.length))
            return juce::Result::fail("Invalid track, part start or length.");
        if (static_cast<bool>(tracks[spec.track]->state["composerFrozen"])) return juce::Result::fail(frozenMessage); // D81
        if (!trackRole::acceptsClips(trackRole::read(tracks[spec.track]->state)))
            return juce::Result::fail("Routing channels and the master cannot hold MIDI or audio parts.");
        if (trackKind::isAudio(tracks[spec.track]->state)) return juce::Result::fail(trackKind::midiPartRefusal);
    }
    edit->getUndoManager().beginNewTransaction("New MIDI parts");
    const auto count = static_cast<int>(parts().size());
    int index = 0;
    for (const auto& spec : specs)
    {
        auto added = te::insertMIDIClip(*tracks[spec.track], "Part " + juce::String(count + ++index),
            edit->tempoSequence.toTime(te::BeatRange { te::BeatPosition::fromBeats(spec.start),
                                                      te::BeatPosition::fromBeats(spec.start + spec.length) }));
        if (!added) return juce::Result::fail("Could not create the part.");
        clip = added;
        setActiveTrack(clip->getTrack()->state);
    }
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::movePart(const juce::ValueTree& identity, int trackIndex, double start)
{
    if (partFrozen(identity)) return juce::Result::fail(frozenMessage); // D81
    if (auto* audio = findAudioPart(identity))
    {
        // D05: an audio part moves like one member of a group move.
        const auto tracks = channelTracks(*edit);
        const auto from = tracks.indexOf(dynamic_cast<te::AudioTrack*>(audio->getTrack()));
        const auto beat = edit->tempoSequence.toBeats(audio->getPosition().getStart()).inBeats();
        return moveParts({ identity }, trackIndex - from, start - beat);
    }
    auto* target = findPart(identity);
    const auto tracks = channelTracks(*edit);
    if (!target || trackIndex < 0 || trackIndex >= tracks.size() || !validPartRange(*edit, start, clipBeats(*target)))
        return juce::Result::fail("Invalid track or part start.");
    if (static_cast<bool>(tracks[trackIndex]->state["composerFrozen"])) return juce::Result::fail(frozenMessage); // D81
    if (!trackRole::acceptsClips(trackRole::read(tracks[trackIndex]->state)))
        return juce::Result::fail("Routing channels and the master cannot hold MIDI or audio parts.");
    if (trackKind::isAudio(tracks[trackIndex]->state)) return juce::Result::fail(trackKind::midiPartRefusal);
    const auto range = edit->tempoSequence.toTime(te::BeatRange { te::BeatPosition::fromBeats(start),
        te::BeatPosition::fromBeats(start + clipBeats(*target)) });
    if (target->getPosition().time == range && target->getTrack() == tracks[trackIndex]) return juce::Result::ok();
    auto articulationMove = directions::describe(*target);
    articulationMove.start = start; articulationMove.end = start + clipBeats(*target); articulationMove.track = tracks[trackIndex]->state;
    if (auto result = directions::preflight(*edit, { articulationMove }); result.failed()) return result;
    edit->getUndoManager().beginNewTransaction("Move MIDI part");
    if (target->getTrack() != tracks[trackIndex] && !target->moveTo(*tracks[trackIndex]))
        return juce::Result::fail("Could not move the part.");
    target->setPosition({ range, target->getPosition().offset });
    if (target == clip.get()) setActiveTrack(tracks[trackIndex]->state);
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::resizePart(const juce::ValueTree& identity, double length)
{
    if (partFrozen(identity)) return juce::Result::fail(frozenMessage); // D81
    if (auto* audio = findAudioPart(identity))
    {
        // D05: the end moves in time; it never passes the end of the file (nor grows while it is missing). D71: the
        // file's end in the part's stretched time.
        const auto position = audio->getPosition();
        const auto startBeat = edit->tempoSequence.toBeats(position.getStart()).inBeats();
        if (!validPartRange(*edit, startBeat, length)) return juce::Result::fail("Invalid part length.");
        auto end = edit->tempoSequence.toTime(te::BeatPosition::fromBeats(startBeat + length));
        const auto missing = mediaMissing(audio->state[te::IDs::source].toString());
        const auto fileEnd = missing ? position.getEnd() : position.getStart() - position.getOffset() + playedLength(*audio);
        end = std::min(end, std::max(fileEnd, missing ? position.getEnd() : position.getStart() + te::TimeDuration::fromSeconds(0.01)));
        end = std::max(end, position.getStart() + te::TimeDuration::fromSeconds(0.01));
        if (std::abs((end - position.getEnd()).inSeconds()) < 1.0e-9) return juce::Result::ok();
        edit->getUndoManager().beginNewTransaction("Resize audio part");
        audio->setPosition({ { position.getStart(), end }, position.getOffset() });
        reconcileCrossfades(); // D70
        modified = true;
        return juce::Result::ok();
    }
    auto* target = findPart(identity);
    if (!target) return juce::Result::fail("Part no longer exists.");
    const auto start = edit->tempoSequence.toBeats(target->getPosition().time.getStart()).inBeats();
    if (!validPartRange(*edit, start, length))
        return juce::Result::fail("Invalid part length.");
    const auto current = clipBeats(*target);
    if (std::abs(current - length) < 1.0e-6) return juce::Result::ok();
    // The part may grow at will, but shortening must never cut a note: leave the composer to move
    // or delete the tail first instead of silently truncating music.
    for (auto* note : target->getSequence().getNotes())
        if (note->getStartBeat().inBeats() + note->getLengthBeats().inBeats() > length + 1.0e-6)
            return juce::Result::fail("The part has notes beyond the new end.");
    const auto loopRange = loopRangeInBeats();
    const auto loopCoversPart = loopEnabled
        && std::abs(loopRange.startBeats - start) < 1.0e-6
        && std::abs(loopRange.endBeats - (start + current)) < 1.0e-6;
    auto articulationResize = directions::describe(*target);
    articulationResize.end = start + length;
    const auto articulationOrigin = directions::origin(articulationResize, edit->tempoSequence);
    if (length < current && articulationResize.loopLength == 0)
        articulationResize.changes = directions::shifted(articulationResize.changes, 0, true,
            std::max(0.0, start - articulationOrigin), start + length - articulationOrigin);
    if (auto result = directions::preflight(*edit, { articulationResize }); result.failed()) return result;
    edit->getUndoManager().beginNewTransaction("Resize MIDI part");
    const auto range = edit->tempoSequence.toTime(te::BeatRange { te::BeatPosition::fromBeats(start),
        te::BeatPosition::fromBeats(start + length) });
    target->setPosition({ range, target->getPosition().offset });
    if (!articulationResize.changes.empty() || target->state.getChildWithName(directions::listType).isValid())
        directions::write(target->state, articulationResize.changes, &edit->getUndoManager());
    if (target == clip.get()) setActiveTrack(target->getTrack()->state);
    // A loop that covered the whole part follows it; a partial loop stays where the composer put it.
    if (loopCoversPart) applyLoopRange();
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::copyPart(const juce::ValueTree& identity)
{
    if (auto* audio = findAudioPart(identity))
    {
        partClipboard = te::ClipCopy::fromClipboardState(araCopyState(*audio), false); // D87: with its ARA edits
        audioClipboardFile = projectPackage::resolve(mediaRoot(), audio->state[te::IDs::source].toString());
        articulationClipboard.reset();
        clipboardLength = clipBeats(*audio);
        return juce::Result::ok();
    }
    auto* source = findPart(identity);
    if (!source) return juce::Result::fail("Part no longer exists.");
    partClipboard = te::ClipCopy::fromClip(*source);
    articulationClipboard = directions::describe(*source);
    clipboardLength = clipBeats(*source);
    return juce::Result::ok();
}
juce::Result ProjectSession::pastePart(int trackIndex, double start)
{
    const auto tracks = channelTracks(*edit);
    if (!partClipboard || trackIndex < 0 || trackIndex >= tracks.size()
        || !validPartRange(*edit, start, clipboardLength))
        return juce::Result::fail("Copy a part and choose a valid track and position.");
    if (static_cast<bool>(tracks[trackIndex]->state["composerFrozen"])) return juce::Result::fail(frozenMessage); // D81
    if (!trackRole::acceptsClips(trackRole::read(tracks[trackIndex]->state)))
        return juce::Result::fail("Routing channels and the master cannot hold MIDI or audio parts.");
    // D05: an audio part pastes with its length in seconds, onto audio and MIDI tracks alike.
    const bool audioCopy = partClipboard->getState().hasType(te::IDs::AUDIOCLIP);
    if (!audioCopy && trackKind::isAudio(tracks[trackIndex]->state)) return juce::Result::fail(trackKind::midiPartRefusal);
    if (audioCopy)
    {
        // The copy names its file relative to its own project: another document would resolve it elsewhere.
        if (projectPackage::resolve(mediaRoot(), partClipboard->getState()[te::IDs::source].toString()) != audioClipboardFile)
            return juce::Result::fail("Paste an audio part in the project it was copied from; import its file here instead.");
        edit->getUndoManager().beginNewTransaction("Paste audio part");
        const auto copied = partClipboard->withNewItemID(*edit);
        auto* added = te::insertClipCopy(*tracks[trackIndex], te::ClipCopy::fromClipboardState(copied.getState().createCopy(), copied.wasInLauncher()));
        if (!added) return juce::Result::fail("Unable to paste the part.");
        const auto seconds = te::TimeDuration::fromSeconds(static_cast<double>(partClipboard->getState()[te::IDs::length]));
        const auto at = edit->tempoSequence.toTime(te::BeatPosition::fromBeats(start));
        added->setPosition({ { at, at + seconds }, added->getPosition().offset });
        added->state.removeProperty(audioTakes::groupID, &edit->getUndoManager()); // D76: a copy comps on its own
        reconcileCrossfades(); // D70
        reconcileAra(); // D87: a pasted ARA part is live at once
        partSelection = { added->state };
        clip = nullptr;
        setActiveTrack(added->getTrack()->state);
        modified = true;
        return juce::Result::ok();
    }
    if (articulationClipboard)
    {
        auto p = *articulationClipboard;
        p.identity = {}; p.track = tracks[trackIndex]->state; p.start = start; p.end = start + clipboardLength;
        if (auto result = directions::preflight(*edit, { p }); result.failed()) return result;
    }
    edit->getUndoManager().beginNewTransaction("Paste MIDI part");
    const auto copied = partClipboard->withNewItemID(*edit);
    auto independent = copied.getState().createCopy();
    independent.removeProperty(te::IDs::linkID, nullptr); independent.removeProperty(te::IDs::groupID, nullptr);
    auto* added = dynamic_cast<te::MidiClip*>(te::insertClipCopy(*tracks[trackIndex], te::ClipCopy::fromClipboardState(independent, copied.wasInLauncher())));
    if (!added) return juce::Result::fail("Unable to paste the part.");
    added->setPosition({ edit->tempoSequence.toTime(te::BeatRange { te::BeatPosition::fromBeats(start),
        te::BeatPosition::fromBeats(start + clipboardLength) }), added->getPosition().offset });
    if (articulationClipboard) directions::write(added->state, articulationClipboard->changes, &edit->getUndoManager(), true);
    clip = added;
    setActiveTrack(clip->getTrack()->state);
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::duplicatePart(const juce::ValueTree& identity)
{
    if (partFrozen(identity)) return juce::Result::fail(frozenMessage); // D81
    if (auto* audio = findAudioPart(identity))
    {
        // D05: the copy starts where the part ends, in time.
        const auto position = audio->getPosition();
        if (position.getEnd() + position.getLength() > te::Edit::getMaximumEditEnd()) return juce::Result::fail("The copy exceeds the project limit.");
        edit->getUndoManager().beginNewTransaction("Duplicate audio part");
        const auto copied = te::ClipCopy::fromClipboardState(araCopyState(*audio), false).withNewItemID(*edit); // D87: with its ARA edits
        auto* added = te::insertClipCopy(*audio->getClipTrack(), te::ClipCopy::fromClipboardState(copied.getState().createCopy(), copied.wasInLauncher()));
        if (!added) return juce::Result::fail("Could not duplicate the part.");
        added->setName(audio->getName() + " copy");
        added->setPosition({ { position.getEnd(), position.getEnd() + position.getLength() }, position.getOffset() });
        added->state.removeProperty(audioTakes::groupID, &edit->getUndoManager()); // D76: a copy comps on its own
        reconcileCrossfades(); // D70
        reconcileAra(); // D87: the copy of an ARA part is live at once
        partSelection = { added->state };
        clip = nullptr;
        setActiveTrack(added->getTrack()->state);
        modified = true;
        return juce::Result::ok();
    }
    auto* source = findPart(identity);
    if (!source) return juce::Result::fail("Part not found.");
    const auto start = edit->tempoSequence.toBeats(source->getPosition().time.getEnd()).inBeats();
    const auto length = clipBeats(*source);
    if (!validPartRange(*edit, start, length)) return juce::Result::fail("The copy exceeds the project limit.");
    auto articulationCopy = directions::describe(*source);
    articulationCopy.identity = {}; articulationCopy.start = start; articulationCopy.end = start + length;
    if (auto result = directions::preflight(*edit, { articulationCopy }); result.failed()) return result;
    edit->getUndoManager().beginNewTransaction("Duplicate MIDI part");
    const auto copied = te::ClipCopy::fromClip(*source).withNewItemID(*edit);
    auto independent = copied.getState().createCopy();
    independent.removeProperty(te::IDs::linkID, nullptr);
    independent.removeProperty(te::IDs::groupID, nullptr);
    auto* added = dynamic_cast<te::MidiClip*>(te::insertClipCopy(*source->getClipTrack(), te::ClipCopy::fromClipboardState(independent, copied.wasInLauncher())));
    if (!added) return juce::Result::fail("Could not duplicate the part.");
    added->setName(source->getName() + " copy");
    added->setPosition({ edit->tempoSequence.toTime(te::BeatRange { te::BeatPosition::fromBeats(start), te::BeatPosition::fromBeats(start + length) }), added->getPosition().offset });
    directions::write(added->state, articulationCopy.changes, &edit->getUndoManager(), true);
    clip = added;
    setActiveTrack(clip->getTrack()->state);
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::deletePart(const juce::ValueTree& identity)
{
    if (partFrozen(identity)) return juce::Result::fail(frozenMessage); // D81
    auto* target = findAnyPart(identity);
    if (!target) return juce::Result::fail("Part no longer exists.");
    edit->getUndoManager().beginNewTransaction(dynamic_cast<te::WaveAudioClip*>(target) ? "Delete audio part" : "Delete MIDI part");
    const bool audio = dynamic_cast<te::WaveAudioClip*>(target) != nullptr;
    target->removeFromParent();
    if (audio) reconcileCrossfades(); // D70: a crossfade with the deleted part ends
    restoreSelection();
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::deleteParts(const std::vector<juce::ValueTree>& identities)
{
    for (const auto& candidate : identities) if (partFrozen(candidate)) return juce::Result::fail(frozenMessage); // D81
    std::vector<te::Clip*> targets;
    targets.reserve(identities.size());
    for (const auto& identity : identities)
    {
        auto* found = findAnyPart(identity);
        if (!found) return juce::Result::fail("Part no longer exists.");
        if (std::find(targets.begin(), targets.end(), found) != targets.end())
            return juce::Result::fail("Part no longer exists.");
        targets.push_back(found);
    }
    if (targets.empty()) return juce::Result::ok();
    // One transaction per erase stroke: a single undo brings the whole stroke back.
    const bool anyAudio = std::any_of(targets.begin(), targets.end(), [](auto* t) { return dynamic_cast<te::WaveAudioClip*>(t) != nullptr; });
    const bool anyMidi = std::any_of(targets.begin(), targets.end(), [](auto* t) { return dynamic_cast<te::MidiClip*>(t) != nullptr; });
    edit->getUndoManager().beginNewTransaction(anyAudio && anyMidi ? "Delete parts" : anyAudio ? "Delete audio parts" : "Delete MIDI parts");
    for (auto* target : targets) target->removeFromParent();
    if (anyAudio) reconcileCrossfades(); // D70
    restoreSelection();
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::renamePart(const juce::ValueTree& identity, const juce::String& name)
{
    if (partFrozen(identity)) return juce::Result::fail(frozenMessage); // D81
    auto* target = findAnyPart(identity);
    if (!target) return juce::Result::fail("Part no longer exists.");
    const auto trimmed = name.trim();
    if (trimmed.isEmpty()) return juce::Result::fail("Enter a part name.");
    // Identity, position, content and routing stay untouched: only the clip's name property changes.
    if (target->getName() == trimmed) return juce::Result::ok();
    edit->getUndoManager().beginNewTransaction("Rename part");
    target->setName(trimmed);
    modified = true;
    return juce::Result::ok();
}
juce::String ProjectSession::partName(const juce::ValueTree& identity) const
{
    if (auto* part = findAnyPart(identity)) return part->getName();
    return {};
}

double ProjectSession::lengthInBeats() const { return clip ? clipBeats(*clip) : 0; }
double ProjectSession::selectedPartStartInBeats() const
{
    return clip ? edit->tempoSequence.toBeats(clip->getPosition().time.getStart()).inBeats() : 0;
}

std::vector<NoteEdit> ProjectSession::notes() const
{
    // Asked by every editor lane on each paint and pointer move: read again only once the edit, the active part, the
    // part selection or the take in the editor changed.
    if (!juce::MessageManager::existsAndIsCurrentThread()) return readEditorNotes();
    EditorNotesKey key { editGeneration(), selectedPart(), partSelection,
                         takeInEditor ? takeInEditor->part : juce::ValueTree(), takeInEditor ? takeInEditor->take : -1 };
    if (!(key == editorNotesKey))
    {
        editorNotesRead = readEditorNotes();
        editorNotesKey = std::move(key);
    }
    return editorNotesRead;
}
std::vector<NoteEdit> ProjectSession::readEditorNotes() const
{
    // D46: every shown part of the selection in the editor frame; the active part comes last so it
    // paints on top and wins hit tests.
    std::vector<NoteEdit> result;
    const auto origin = editorOriginInBeats();
    auto parts = editorParts(false);
    std::stable_partition(parts.begin(), parts.end(), [this](te::MidiClip* part) { return part != clip.get(); });
    for (auto* part : parts)
    {
        auto list = notes(part->state);
        if (part == editedTakePart())
        {
            // D66: every note of the take in the editor, played or parked.
            list.clear();
            for (const auto& e : takes::eventsOf(*part, takeInEditor->take))
                if (e.tree.hasType(te::IDs::NOTE))
                    list.push_back({ e.tree, { takes::beatOf(e.tree), static_cast<double>(e.tree[te::IDs::l]),
                                               static_cast<int>(e.tree[te::IDs::p]), static_cast<int>(e.tree[te::IDs::v]) } });
        }
        for (auto note : list)
        {
            note.value.start += partStartInBeats(*part) - origin;
            result.push_back(note);
        }
    }
    return result;
}

std::vector<NoteEdit> ProjectSession::ghostNotes() const
{
    std::vector<NoteEdit> result;
    const auto origin = editorOriginInBeats();
    for (auto* part : editorParts(true))
        if (part != clip.get() && partVisibility(part->state) == PartVisibility::ghost)
            for (auto note : notes(part->state))
            {
                note.value.start += partStartInBeats(*part) - origin;
                result.push_back(note);
            }
    return result;
}

std::vector<NoteEdit> ProjectSession::notes(const juce::ValueTree& identity) const
{
    std::vector<NoteEdit> result;
    auto* part = findPart(identity);
    if (!part) return result;
    for (auto* note : part->getSequence().getNotes())
        result.push_back({ note->state, { note->getStartBeat().inBeats(), note->getLengthBeats().inBeats(),
                                         note->getNoteNumber(), note->getVelocity() } });
    return result;
}

namespace
{
const juce::Identifier lANES ("LANES"), lANE ("LANE");
const juce::Identifier lANENumber ("controllerType"), lANEHeight ("height"), lANECollapsed ("collapsed");
const juce::Identifier lANEVelocityHeight ("velocityHeight"), lANEName ("name");
}

std::vector<controller::Point> ProjectSession::controllerPoints (const juce::ValueTree& identity, int type) const
{
    std::vector<controller::Point> points;
    auto* part = findPart (identity);
    if (part == nullptr || ! controller::isEditable (type)) return points;
    // D66: the take in the editor, read through a detached list of copies.
    juce::ValueTree copies (te::IDs::SEQUENCE);
    if (part == editedTakePart())
        for (const auto& e : takes::eventsOf (*part, takeInEditor->take))
            if (e.tree.hasType (te::IDs::CONTROL)) copies.appendChild (e.tree.createCopy(), nullptr);
    std::optional<te::MidiList> take;
    if (part == editedTakePart()) take.emplace (copies, nullptr);
    for (auto* event : (take ? *take : part->getSequence()).getControllerEvents())
        if (event != nullptr && event->getType() == type)
            points.push_back ({ event->getBeatPosition().inBeats(),
                                controller::editableValue (type, event->getControllerValue()),
                                controller::curveOf (*event) });
    std::sort (points.begin(), points.end(), [] (const controller::Point& a, const controller::Point& b)
    { return a.beat < b.beat; });
    return points;
}

juce::Result ProjectSession::setControllerPoints (const juce::ValueTree& identity, int type,
                                                  std::vector<controller::Point> points,
                                                  const juce::String& transaction)
{
    auto* part = findPart (identity);
    if (part == nullptr) return juce::Result::fail ("Select a part before editing its controllers.");
    if (! controller::isEditable (type)) return juce::Result::fail ("This controller has no lane.");
    const auto maximum = controller::maximumValue (type);
    std::sort (points.begin(), points.end(), [] (const controller::Point& a, const controller::Point& b)
    { return a.beat < b.beat; });
    const auto length = clipBeats (*part);
    for (size_t i = 0; i < points.size(); ++i)
    {
        if (! std::isfinite (points[i].beat) || points[i].beat < 0 || points[i].beat >= length)
            return juce::Result::fail ("Controller points must stay inside the part.");
        if (points[i].value < 0 || points[i].value > maximum)
            return juce::Result::fail ("Controller value is out of range.");
        if (i > 0 && points[i].beat - points[i - 1].beat < 1.0e-9)
            return juce::Result::fail ("Two controller points cannot share a beat.");
        if (! std::isfinite (points[i].curve))
            return juce::Result::fail ("Controller curvature is not a number.");
        // Switches never bend, and the last point has no segment to bend.
        points[i].curve = controller::isContinuous (type) && i + 1 < points.size()
            ? juce::jlimit (-curve::maximumBend, curve::maximumBend, points[i].curve) : 0.0;
    }
    // An identical batch is not a document change.
    if (points == controllerPoints (identity, type)) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    TakeFocus focus (*this, history, part);
    focus.begin (transaction);
    auto& sequence = part->getSequence();
    std::vector<te::MidiControllerEvent*> stale;
    for (auto* event : sequence.getControllerEvents())
        if (event != nullptr && event->getType() == type) stale.push_back (event);
    for (auto* event : stale) sequence.removeControllerEvent (*event, &history);
    for (const auto& point : points)
        if (auto* event = sequence.addControllerEvent (te::BeatPosition::fromBeats (point.beat), type,
                                                       controller::storedValue (type, point.value), &history);
            event != nullptr && std::abs (point.curve) > 1.0e-9)
            event->state.setProperty (controller::curveProperty, point.curve, &history);
    if (! focus.active()) history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}

std::vector<ProjectSession::ControllerLaneView> ProjectSession::controllerLanes (const juce::ValueTree& identity) const
{
    std::vector<ControllerLaneView> lanes;
    auto* part = findPart (identity);
    if (part == nullptr) return lanes;
    for (auto lane : part->state.getChildWithName (lANES))
    {
        if (! lane.hasType (lANE)) continue;
        ControllerLaneView view;
        view.type = static_cast<int> (lane.getProperty (lANENumber, 1));
        if (! controller::isEditable (view.type)) continue;
        if (std::any_of (lanes.begin(), lanes.end(), [&] (const auto& other) { return other.type == view.type; }))
            continue;
        view.height = juce::jlimit (style::roll::laneMinimumHeight, style::roll::laneMaximumHeight,
                                    static_cast<int> (lane.getProperty (lANEHeight, style::roll::controllerLaneHeight)));
        view.collapsed = static_cast<bool> (lane.getProperty (lANECollapsed, false));
        view.name = lane.getProperty (lANEName, {}).toString().trim();
        lanes.push_back (view);
    }
    return lanes;
}

namespace
{
juce::ValueTree findLane (int type, juce::ValueTree lanes)
{
    for (auto lane : lanes)
        if (lane.hasType (lANE) && static_cast<int> (lane.getProperty (lANENumber, 1)) == type) return lane;
    return {};
}
}

juce::Result ProjectSession::addControllerLane (const juce::ValueTree& identity, int type)
{
    auto* part = findPart (identity);
    if (part == nullptr) return juce::Result::fail ("Select a part before adding a controller lane.");
    if (! controller::isEditable (type)) return juce::Result::fail ("This controller has no lane.");
    const auto existing = controllerLanes (identity);
    if (std::any_of (existing.begin(), existing.end(), [type] (const ControllerLaneView& lane)
                     { return lane.type == type; }))
        return juce::Result::ok();
    auto lanes = part->state.getChildWithName (lANES);
    if (! lanes.isValid())
    {
        lanes = juce::ValueTree (lANES);
        part->state.addChild (lanes, -1, nullptr);
    }
    juce::ValueTree lane (lANE);
    lane.setProperty (lANENumber, type, nullptr);
    lane.setProperty (lANEHeight, style::roll::controllerLaneHeight, nullptr);
    lane.setProperty (lANECollapsed, false, nullptr);
    lanes.addChild (lane, -1, nullptr);
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::removeControllerLane (const juce::ValueTree& identity, int type)
{
    auto* part = findPart (identity);
    if (part == nullptr) return juce::Result::fail ("Select a part before removing a controller lane.");
    auto lanes = part->state.getChildWithName (lANES);
    auto lane = findLane (type, lanes);
    if (! lane.isValid()) return juce::Result::ok();
    lanes.removeChild (lane, nullptr);
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::setControllerLaneHeight (const juce::ValueTree& identity, int type, int height)
{
    auto* part = findPart (identity);
    if (part == nullptr) return juce::Result::fail ("Select a part before resizing a controller lane.");
    if (height < style::roll::laneMinimumHeight || height > style::roll::laneMaximumHeight)
        return juce::Result::fail ("Lane height is outside the supported range.");
    auto lane = findLane (type, part->state.getChildWithName (lANES));
    if (! lane.isValid()) return juce::Result::fail ("This part has no such controller lane.");
    if (static_cast<int> (lane.getProperty (lANEHeight, style::roll::controllerLaneHeight)) == height) return juce::Result::ok();
    lane.setProperty (lANEHeight, height, nullptr);
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::setControllerLaneCollapsed (const juce::ValueTree& identity, int type, bool collapsed)
{
    auto* part = findPart (identity);
    if (part == nullptr) return juce::Result::fail ("Select a part before collapsing a controller lane.");
    auto lane = findLane (type, part->state.getChildWithName (lANES));
    if (! lane.isValid()) return juce::Result::fail ("This part has no such controller lane.");
    if (static_cast<bool> (lane.getProperty (lANECollapsed, false)) == collapsed) return juce::Result::ok();
    lane.setProperty (lANECollapsed, collapsed, nullptr);
    modified = true;
    return juce::Result::ok();
}

int ProjectSession::velocityLaneHeight (const juce::ValueTree& identity) const
{
    auto* part = findPart (identity);
    if (part == nullptr) return style::roll::velocityLaneHeight;
    const auto lanes = part->state.getChildWithName (lANES);
    return juce::jlimit (style::roll::laneMinimumHeight, style::roll::laneMaximumHeight,
                         static_cast<int> (lanes.getProperty (lANEVelocityHeight, style::roll::velocityLaneHeight)));
}

juce::Result ProjectSession::setVelocityLaneHeight (const juce::ValueTree& identity, int height)
{
    auto* part = findPart (identity);
    if (part == nullptr) return juce::Result::fail ("Select a part before resizing the velocity lane.");
    if (height < style::roll::laneMinimumHeight || height > style::roll::laneMaximumHeight)
        return juce::Result::fail ("Lane height is outside the supported range.");
    if (velocityLaneHeight (identity) == height) return juce::Result::ok();
    auto lanes = part->state.getChildWithName (lANES);
    if (! lanes.isValid())
    {
        lanes = juce::ValueTree (lANES);
        part->state.addChild (lanes, -1, nullptr);
    }
    lanes.setProperty (lANEVelocityHeight, height, nullptr);
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::renameControllerLane (const juce::ValueTree& identity, int type, const juce::String& name)
{
    auto* part = findPart (identity);
    if (part == nullptr) return juce::Result::fail ("Select a part before renaming its controller lanes.");
    auto lane = findLane (type, part->state.getChildWithName (lANES));
    if (! lane.isValid()) return juce::Result::fail ("This part has no such controller lane.");
    auto trimmed = name.trim();
    if (trimmed.length() > 48) trimmed = trimmed.substring (0, 48);
    for (auto character : trimmed)
        if (character < 0x20 || character == 0x7f)
            return juce::Result::fail ("A lane name cannot contain control characters.");
    if (lane.getProperty (lANEName, {}).toString() == trimmed) return juce::Result::ok();
    if (trimmed.isEmpty()) lane.removeProperty (lANEName, nullptr);
    else lane.setProperty (lANEName, trimmed, nullptr);
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::simplifyControllerLane (const juce::ValueTree& identity, int type)
{
    const auto points = controllerPoints (identity, type);
    if (points.size() < 3) return juce::Result::ok();
    // Two percent of the controller range, with one point per 1/32 beat at most.
    // A bent segment is kept whole: only the straight runs between bends are decimated.
    std::vector<controller::Point> simplified;
    size_t runStart = 0;
    const auto flush = [&] (size_t last)
    {
        const std::vector<controller::Point> run (points.begin() + (std::ptrdiff_t) runStart, points.begin() + (std::ptrdiff_t) last + 1);
        const auto kept = controller::simplify (run, type, controller::maximumValue (type) * 0.02, 1.0 / 32.0);
        simplified.insert (simplified.end(), kept.begin(), kept.end());
        runStart = last + 1;
    };
    for (size_t i = 0; i + 1 < points.size(); ++i)
        if (std::abs (points[i].curve) > 1.0e-9) flush (i);
    if (runStart < points.size()) flush (points.size() - 1);
    if (simplified.size() >= points.size()) return juce::Result::ok();
    return setControllerPoints (identity, type, simplified, "Simplify controller lane");
}

std::optional<int> ProjectSession::inheritedControllerValue (const juce::ValueTree& identity, int type) const
{
    auto* part = findPart (identity);
    if (part == nullptr || ! controller::isEditable (type)) return std::nullopt;
    auto* track = part->getAudioTrack();
    if (track == nullptr) return std::nullopt;
    const auto start = part->getPosition().time.getStart();
    std::vector<te::MidiClip*> earlier;
    for (auto* item : track->getClips())
        if (auto* midi = dynamic_cast<te::MidiClip*> (item))
            if (midi != part && midi->getPosition().time.getEnd() <= start) earlier.push_back (midi);
    if (earlier.empty()) return std::nullopt;
    const auto channel = part->getMidiChannel().getChannelNumber();
    const auto snapshot = chase::build (earlier);
    std::optional<int> value;
    chase::resolve (*snapshot, start.inSeconds(), [&] (const chase::Event& event)
    {
        if (event.channel != channel) return;
        if (event.kind == chase::Kind::controller && controller::isControllerNumber (type) && event.number == type)
            value = event.value;
        else if (event.kind == chase::Kind::pitchBend && controller::isPitchBend (type))
            value = event.value;
        else if (event.kind == chase::Kind::channelPressure && type == controller::channelPressureType)
            value = event.value;
    });
    return value;
}

juce::Result ProjectSession::validateNoteFields(const NoteValue& value)
{
    if (!std::isfinite(value.start) || !std::isfinite(value.duration) || value.duration <= 0)
        return juce::Result::fail("A note needs a positive length and must stay inside the part.");
    if (value.pitch < 0 || value.pitch > 127 || value.velocity < 1 || value.velocity > 127)
        return juce::Result::fail("Pitch: 0-127. Velocity: 1-127.");
    return juce::Result::ok();
}

void ProjectSession::applyNoteDrivenPartGrowth(te::MidiClip& part, double newStart, double newLength, double shift,
                                                juce::UndoManager& history)
{
    if (newLength <= 0.0) return;
    const auto articulationChanges = directions::describe(part).changes;
    const auto previousStart = partStartInBeats(part);
    const auto previousLength = clipBeats(part);
    const auto loopRange = loopRangeInBeats();
    const auto loopCoversPart = loopEnabled
        && std::abs(loopRange.startBeats - previousStart) < 1.0e-6
        && std::abs(loopRange.endBeats - (previousStart + previousLength)) < 1.0e-6;
    const auto range = edit->tempoSequence.toTime(te::BeatRange {
        te::BeatPosition::fromBeats(newStart),
        te::BeatPosition::fromBeats(newStart + newLength) });
    const auto contentStart = part.getContentStartBeat().inBeats();
    part.setPosition({ range, part.getPosition().offset });
    if (std::abs(shift) > 1.0e-9)
    {
        part.getSequence().moveAllBeatPositions(te::BeatDuration::fromBeats(shift), &history);
        takes::shift(part.state, shift, &history); // D66: comp sections and parked takes keep their place
        if (!articulationChanges.empty()) directions::write(part.state, directions::shifted(articulationChanges, shift, false, 0, 0), &history);
    }
    moveRegionAutomation(part, contentStart - part.getContentStartBeat().inBeats(), false, history);
    if (loopCoversPart) applyLoopRange();
}

std::optional<ProjectSession::PartGrowth> ProjectSession::planPartGrowth(const te::MidiClip& part, double minimumStart,
                                                                          double maximumEnd) const
{
    const auto partStart = partStartInBeats(part);
    const auto length = clipBeats(part);
    PartGrowth growth;
    growth.shift = minimumStart < 0.0 ? -minimumStart : 0.0;
    if (minimumStart < 0.0 && partStart + minimumStart < -1.0e-9) return std::nullopt;
    growth.start = partStart + std::min(0.0, minimumStart);
    growth.length = std::max(length, maximumEnd) + growth.shift;
    growth.grow = growth.shift > 1.0e-9 || growth.length > length + 1.0e-9;
    return growth;
}

double ProjectSession::partStartInBeats(const te::MidiClip& part) const
{
    return edit->tempoSequence.toBeats(part.getPosition().time.getStart()).inBeats();
}

juce::Result ProjectSession::validate(const NoteValue& value, double clipLength)
{
    // A part's length comes back from seconds, so a note ending exactly on the part end may overshoot
    // it by a rounding error; a nanobeat is far below any tick.
    constexpr double rounding = 1.0e-9;
    if (!std::isfinite(value.start) || !std::isfinite(value.duration) || value.start < 0
        || value.start >= clipLength || value.duration <= 0 || value.duration > clipLength - value.start + rounding)
        return juce::Result::fail("A note needs a positive length and must stay inside the part.");
    if (value.pitch < 0 || value.pitch > 127 || value.velocity < 1 || value.velocity > 127)
        return juce::Result::fail("Pitch: 0-127. Velocity: 1-127.");
    return juce::Result::ok();
}

juce::Result ProjectSession::addNotes(const std::vector<NoteValue>& values, std::vector<juce::ValueTree>& added, const juce::String& undoName)
{
    if (clip && partFrozen(clip->state)) return juce::Result::fail(frozenMessage); // D81
    if (!clip) return juce::Result::fail("Select a MIDI part before editing notes.");
    if (values.empty())
        return juce::Result::ok();
    // D46: values arrive in the editor frame; new notes always go into the active part.
    auto& history = edit->getUndoManager();
    TakeFocus focus(*this, history, clip.get());
    const auto toLocal = editorOriginInBeats() - selectedPartStartInBeats();
    auto& sequence = clip->getSequence();
    double minimumStart = 0.0, maximumEnd = 0.0;
    for (auto* note : sequence.getNotes())
    {
        minimumStart = std::min(minimumStart, note->getStartBeat().inBeats());
        maximumEnd = std::max(maximumEnd, note->getStartBeat().inBeats() + note->getLengthBeats().inBeats());
    }
    for (const auto& value : values)
    {
        if (auto result = validateNoteFields(value); result.failed())
            return result;
        minimumStart = std::min(minimumStart, value.start + toLocal);
        maximumEnd = std::max(maximumEnd, value.start + toLocal + value.duration);
    }
    const auto growth = planPartGrowth(*clip, minimumStart, maximumEnd);
    if (!growth) return juce::Result::fail("Notes cannot start before the project start.");
    if (growth->grow)
    {
        auto p = directions::describe(*clip);
        p.start = growth->start; p.end = growth->start + growth->length;
        p.changes = directions::shifted(p.changes, growth->shift, false, 0, 0);
        if (auto result = directions::preflight(*edit, { p }); result.failed()) return result;
    }
    focus.begin(undoName);
    if (growth->grow)
        applyNoteDrivenPartGrowth(*clip, growth->start, growth->length, growth->shift, history);
    added.clear();
    for (const auto& value : values)
        added.push_back(sequence.addNote(value.pitch, te::BeatPosition::fromBeats(value.start + toLocal + growth->shift),
            te::BeatDuration::fromBeats(value.duration), value.velocity, 0, &history)->state);
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::editNotes(const std::vector<NoteEdit>& changes, const juce::String& undoName)
{
    if (clip && partFrozen(clip->state)) return juce::Result::fail(frozenMessage); // D81
    if (!clip) return juce::Result::fail("Select a MIDI part before editing notes.");
    // D46: a change may touch notes of several selected parts; each stays in its own part and grows
    // on its own, all in one transaction. Values arrive in the editor frame.
    auto& history = edit->getUndoManager();
    TakeFocus focus(*this, history, clip.get());
    const auto origin = editorOriginInBeats();
    struct Target { te::MidiNote* note; NoteValue value; };
    std::map<te::MidiClip*, std::vector<Target>> byPart;
    std::unordered_set<te::MidiNote*> unique;
    bool differs = false;
    const auto selected = editorParts(true);
    for (const auto& change : changes)
    {
        if (auto result = validateNoteFields(change.value); result.failed())
            return result;
        te::MidiClip* owner = nullptr;
        te::MidiNote* note = nullptr;
        for (auto* part : selected)
            if ((note = part->getSequence().getNoteFor(change.identity)) != nullptr) { owner = part; break; }
        if (!note || !unique.insert(note).second)
            return juce::Result::fail("A note is missing or repeated in the selection.");
        auto local = change.value;
        local.start += origin - partStartInBeats(*owner);
        byPart[owner].push_back({ note, local });
        differs |= NoteValue { note->getStartBeat().inBeats(), note->getLengthBeats().inBeats(),
                               note->getNoteNumber(), note->getVelocity() } != local;
    }
    std::map<te::MidiClip*, PartGrowth> growths;
    bool grow = false;
    for (auto& [part, targets] : byPart)
    {
        double minimumStart = 0.0, maximumEnd = 0.0;
        for (auto* note : part->getSequence().getNotes())
        {
            auto value = NoteValue { note->getStartBeat().inBeats(), note->getLengthBeats().inBeats(),
                                     note->getNoteNumber(), note->getVelocity() };
            for (const auto& target : targets)
                if (target.note == note) value = target.value;
            minimumStart = std::min(minimumStart, value.start);
            maximumEnd = std::max(maximumEnd, value.start + value.duration);
        }
        const auto growth = planPartGrowth(*part, minimumStart, maximumEnd);
        if (!growth) return juce::Result::fail("Notes cannot start before the project start.");
        growths[part] = *growth;
        grow |= growth->grow;
    }
    if (!differs && !grow)
        return juce::Result::ok();
    std::vector<directions::Part> articulationGrowth;
    for (const auto& [part, growth] : growths)
        if (growth.grow)
        {
            auto p = directions::describe(*part);
            p.start = growth.start; p.end = growth.start + growth.length;
            p.changes = directions::shifted(p.changes, growth.shift, false, 0, 0);
            articulationGrowth.push_back(std::move(p));
        }
    if (!articulationGrowth.empty())
        if (auto result = directions::preflight(*edit, articulationGrowth); result.failed()) return result;
    focus.begin(undoName);
    for (auto& [part, targets] : byPart)
    {
        const auto& growth = growths[part];
        if (growth.grow)
            applyNoteDrivenPartGrowth(*part, growth.start, growth.length, growth.shift, history);
        for (const auto& target : targets)
        {
            target.note->setStartAndLength(te::BeatPosition::fromBeats(target.value.start + growth.shift),
                                           te::BeatDuration::fromBeats(target.value.duration), &history);
            target.note->setNoteNumber(target.value.pitch, &history);
            target.note->setVelocity(target.value.velocity, &history);
        }
    }
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::deleteNotes(const std::vector<juce::ValueTree>& identities, const juce::String& undoName)
{
    if (clip && partFrozen(clip->state)) return juce::Result::fail(frozenMessage); // D81
    if (!clip) return juce::Result::fail("Select a MIDI part before editing notes.");
    auto& history = edit->getUndoManager();
    TakeFocus focus(*this, history, clip.get());
    std::vector<std::pair<te::MidiClip*, te::MidiNote*>> targets;
    std::unordered_set<te::MidiNote*> unique;
    const auto selected = editorParts(true);
    for (const auto& identity : identities)
    {
        te::MidiClip* owner = nullptr;
        te::MidiNote* note = nullptr;
        for (auto* part : selected)
            if ((note = part->getSequence().getNoteFor(identity)) != nullptr) { owner = part; break; }
        if (!note || !unique.insert(note).second)
            return juce::Result::fail("A note is missing or repeated in the selection.");
        targets.emplace_back(owner, note);
    }
    if (targets.empty())
        return juce::Result::ok();
    focus.begin(undoName);
    for (auto [part, note] : targets)
        part->getSequence().removeNote(*note, &history);
    modified = true;
    return juce::Result::ok();
}

namespace
{
constexpr double scissorTick = 1.0 / 960.0;
// Sorted cuts strictly inside (start, end), each at least one tick from the edges and from each other.
std::vector<double> cutsInside(std::vector<double> beats, double start, double end)
{
    std::sort(beats.begin(), beats.end());
    std::vector<double> kept;
    double previous = start;
    for (const auto beat : beats)
        if (beat - previous >= scissorTick - 1.0e-9 && end - beat >= scissorTick - 1.0e-9)
        {
            kept.push_back(beat);
            previous = beat;
        }
    return kept;
}
}

juce::Result ProjectSession::splitNotes(const std::vector<juce::ValueTree>& identities, const std::vector<double>& beats)
{
    if (clip && partFrozen(clip->state)) return juce::Result::fail(frozenMessage); // D81
    if (!clip) return juce::Result::fail("Select a MIDI part before editing notes.");
    auto& history = edit->getUndoManager();
    TakeFocus focus(*this, history, clip.get());
    const auto origin = editorOriginInBeats();
    const auto selected = editorParts(true);
    struct Job { te::MidiClip* part; te::MidiNote* note; std::vector<double> cuts; };
    std::vector<Job> jobs;
    for (const auto& identity : identities)
    {
        te::MidiClip* owner = nullptr;
        te::MidiNote* note = nullptr;
        for (auto* part : selected)
            if ((note = part->getSequence().getNoteFor(identity)) != nullptr) { owner = part; break; }
        if (!note) return juce::Result::fail("Note not found.");
        const auto shift = origin - partStartInBeats(*owner);
        const auto start = note->getStartBeat().inBeats();
        std::vector<double> local;
        for (const auto beat : beats) local.push_back(beat + shift);
        if (auto cuts = cutsInside(local, start, start + note->getLengthBeats().inBeats()); !cuts.empty())
            jobs.push_back({ owner, note, std::move(cuts) });
    }
    if (jobs.empty()) return juce::Result::ok();
    focus.begin("Split notes");
    for (const auto& job : jobs)
    {
        const auto start = job.note->getStartBeat().inBeats();
        const auto end = start + job.note->getLengthBeats().inBeats();
        const auto pitch = job.note->getNoteNumber(), velocity = job.note->getVelocity(), colour = job.note->getColour();
        job.note->setStartAndLength(te::BeatPosition::fromBeats(start), te::BeatDuration::fromBeats(job.cuts.front() - start), &history);
        for (size_t i = 0; i < job.cuts.size(); ++i)
        {
            const auto to = i + 1 < job.cuts.size() ? job.cuts[i + 1] : end;
            job.part->getSequence().addNote(pitch, te::BeatPosition::fromBeats(job.cuts[i]),
                te::BeatDuration::fromBeats(to - job.cuts[i]), velocity, colour, &history);
        }
    }
    modified = true;
    return juce::Result::ok();
}

bool ProjectSession::splitCrossesNotes(const std::vector<juce::ValueTree>& identities, const std::vector<double>& beats) const
{
    for (const auto& identity : identities)
        if (auto* part = findPart(identity))
        {
            const auto start = partStartInBeats(*part);
            for (const auto cut : cutsInside(beats, start, start + clipBeats(*part)))
                for (auto* note : part->getSequence().getNotes())
                {
                    const auto from = start + note->getStartBeat().inBeats();
                    if (from < cut - 1.0e-6 && from + note->getLengthBeats().inBeats() > cut + 1.0e-6) return true;
                }
        }
    return false;
}

juce::Result ProjectSession::splitParts(const std::vector<juce::ValueTree>& identities, const std::vector<double>& beats, bool cutNotes)
{
    for (const auto& candidate : identities) if (partFrozen(candidate)) return juce::Result::fail(frozenMessage); // D81
    struct Job { te::MidiClip* part; std::vector<double> cuts; };
    std::vector<Job> jobs;
    struct AudioJob { te::WaveAudioClip* part; std::vector<double> cuts; };
    std::vector<AudioJob> audioJobs;
    for (const auto& identity : identities)
    {
        if (auto* audio = findAudioPart(identity))
        {
            const auto range = edit->tempoSequence.toBeats(audio->getPosition().time);
            if (auto cuts = cutsInside(beats, range.getStart().inBeats(), range.getEnd().inBeats()); !cuts.empty())
                audioJobs.push_back({ audio, std::move(cuts) });
            continue;
        }
        auto* part = findPart(identity);
        if (!part) return juce::Result::fail("Part no longer exists.");
        const auto start = partStartInBeats(*part);
        if (auto cuts = cutsInside(beats, start, start + clipBeats(*part)); !cuts.empty())
            jobs.push_back({ part, std::move(cuts) });
    }
    if (jobs.empty() && audioJobs.empty()) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    std::vector<directions::Part> articulationPieces;
    for (const auto& job : jobs)
    {
        const auto original = directions::describe(*job.part);
        auto from = original.start;
        for (const auto cut : job.cuts)
        {
            articulationPieces.push_back(directions::slice(original, from, cut, edit->tempoSequence));
            from = cut;
        }
        articulationPieces.push_back(directions::slice(original, from, original.end, edit->tempoSequence));
    }
    if (auto result = directions::preflight(*edit, articulationPieces); result.failed()) return result;
    history.beginNewTransaction(jobs.empty() ? "Split audio parts" : audioJobs.empty() ? "Split MIDI parts" : "Split parts");
    // D05: Tracktion's split keeps each audio piece's offset into the file, so the pieces play as the whole did.
    for (const auto& job : audioJobs)
    {
        // D87: every piece of an ARA part keeps the plugin's edits; Tracktion restores them from this capture.
        if (auto* audio = dynamic_cast<te::AudioClipBase*>(job.part); audio != nullptr && audio->isUsingARA()) audio->captureARAStateToValueTree();
        te::Clip* piece = job.part;
        for (const auto cut : job.cuts)
        {
            piece = job.part->getClipTrack()->splitClip(*piece, edit->tempoSequence.toTime(te::BeatPosition::fromBeats(cut)));
            if (!piece) return juce::Result::fail("Could not split the part.");
        }
    }
    // D70: Tracktion gives the cut edges no fade; a crossfade at the outer edges stays with its piece.
    if (!audioJobs.empty()) reconcileCrossfades();
    for (const auto& job : jobs)
    {
        auto* track = job.part->getClipTrack();
        std::vector<te::MidiClip*> pieces { job.part };
        for (const auto cut : job.cuts)
        {
            auto* right = dynamic_cast<te::MidiClip*>(track->splitClip(*pieces.back(), edit->tempoSequence.toTime(te::BeatPosition::fromBeats(cut))));
            if (!right) return juce::Result::fail("Could not split the part.");
            pieces.push_back(right);
        }
        // Tracktion copies the whole sequence into every piece: keep each piece's own notes and
        // controllers, and give the later pieces offset 0 so note starts stay part-local.
        for (size_t i = 0; i < pieces.size(); ++i)
        {
            auto* piece = pieces[i];
            const bool first = i == 0, last = i + 1 == pieces.size();
            auto& sequence = piece->getSequence();
            const auto from = piece->getContentBeatAtTime(piece->getPosition().getStart()).inBeats();
            const auto to = piece->getContentBeatAtTime(piece->getPosition().getEnd()).inBeats();
            struct Whole { int pitch, velocity, colour; double start, length; };
            std::vector<Whole> whole;
            if (!cutNotes)
            {
                // A note belongs to the piece it starts in; a crossing one is restored whole afterwards.
                std::vector<te::MidiNote*> foreign;
                for (auto* note : sequence.getNotes())
                {
                    const auto start = note->getStartBeat().inBeats(), end = start + note->getLengthBeats().inBeats();
                    if (!first && start < from - 1.0e-6) foreign.push_back(note);
                    else if (!last && start < to - 1.0e-6 && end > to + 1.0e-6)
                        whole.push_back({ note->getNoteNumber(), note->getVelocity(), note->getColour(),
                                          start - (first ? 0.0 : from), end - start });
                }
                for (auto* note : foreign) sequence.removeNote(*note, &history);
            }
            const auto contentStart = piece->getContentStartBeat().inBeats();
            // D66: each piece keeps the parked takes that start inside it, moved as its notes are.
            takes::keepWithin(piece->state, from, to, &history);
            if (!first || !last) piece->trimBeyondEnds(!first, !last, &history);
            takes::shift(piece->state, contentStart - piece->getContentStartBeat().inBeats(), &history);
            moveRegionAutomation(*piece, contentStart - piece->getContentStartBeat().inBeats(), true, history);
            directions::rebase(*piece, contentStart, true, history, !first);
            for (const auto& item : whole)
                for (auto* note : sequence.getNotes())
                    if (note->getNoteNumber() == item.pitch && std::abs(note->getStartBeat().inBeats() - item.start) < 1.0e-6)
                    {
                        note->setStartAndLength(te::BeatPosition::fromBeats(item.start), te::BeatDuration::fromBeats(item.length), &history);
                        break;
                    }
        }
    }
    if (!audioJobs.empty()) reconcileAra(); // D87: the pieces of an ARA part are live at once
    restoreSelection();
    modified = true;
    return juce::Result::ok();
}

bool ProjectSession::undo()
{
    tapSequence.reset();
    tapInhibitor.reset();
    endChannelGesture();
    endTrackStateGesture();
    stop();
    endTakeSolos(); // D76: the history holds the comp, never a solo
    edit->getUndoManager().beginNewTransaction();
    {
        // D87: an undone step may take a part out of ARA; its proxy must not outlive it in the playback graph.
        const std::optional<AraGraphRelease> release = captureAraEdits() ? std::optional<AraGraphRelease>(std::in_place, *this) : std::nullopt;
        if (!edit->getUndoManager().undo()) return false;
        reconcileAra(); // restored ARA parts get their plugin and its edits back
    }
    // Restored state can carry ordinal route numbers from another track order.
    reconcileRouting();
    reconnectRegionAutomation();
    restoreSelection();
    resumeWarpRenders(); // D73: a part's source follows its restored warp markers
    stop();
    // D90: restored loop locators reach the transport now, not only at the next play.
    if (loopEnabled) applyLoopRange();
    updateAudioInputs();
    reconcileFreezes(false); // D81: a restored freeze without its file plays live
    reconcileDisabled(); // D83: the plugins follow the restored flags
    edit->restartPlayback();
    updateLowLatency();
    syncMacrosFromState();
    refreshChordPlayback();
    modified = true;
    return true;
}
bool ProjectSession::redo()
{
    tapSequence.reset();
    tapInhibitor.reset();
    endTrackStateGesture();
    cancelInstrumentLoad();
    stop();
    endTakeSolos();
    {
        const std::optional<AraGraphRelease> release = captureAraEdits() ? std::optional<AraGraphRelease>(std::in_place, *this) : std::nullopt;
        if (!edit->getUndoManager().redo()) return false;
        reconcileAra();
    }
    reconcileRouting();
    reconnectRegionAutomation();
    restoreSelection();
    resumeWarpRenders(); // D73: a part's source follows its restored warp markers
    stop();
    // D90: restored loop locators reach the transport now, not only at the next play.
    if (loopEnabled) applyLoopRange();
    updateAudioInputs();
    reconcileFreezes(false); // D81: a restored freeze without its file plays live
    reconcileDisabled(); // D83: the plugins follow the restored flags
    edit->restartPlayback();
    updateLowLatency();
    syncMacrosFromState();
    refreshChordPlayback();
    modified = true;
    return true;
}
bool ProjectSession::canUndo() const { return edit->getUndoManager().canUndo(); }
bool ProjectSession::canRedo() const { return edit->getUndoManager().canRedo(); }
juce::String ProjectSession::undoDescription() const { return edit->getUndoManager().getUndoDescription(); }
juce::String ProjectSession::redoDescription() const { return edit->getUndoManager().getRedoDescription(); }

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


// ---------------------------------------------------------------------------
// Visual folders and bus folders (D27)
//
// A folder is a named, coloured group of arrangement channels. Visual folders change
// presentation only: their members keep their own outputs. A folder becomes a bus folder
// only through an explicit conversion, which creates a subgroup bus and routes the members
// into it, saving each member's previous output so the conversion stays reversible.
// ---------------------------------------------------------------------------

juce::ValueTree ProjectSession::folderList(bool create)
{
    auto list = edit->state.getChildWithName(trackFolder::list);
    if (!list.isValid() && create)
        list = edit->state.getOrCreateChildWithName(trackFolder::list, &edit->getUndoManager());
    return list;
}
juce::ValueTree ProjectSession::findFolderTree(const juce::String& id) const
{
    auto list = edit->state.getChildWithName(trackFolder::list);
    if (!list.isValid()) return {};
    for (auto child : list)
        if (child.hasType(trackFolder::folder) && child[trackFolder::id].toString() == id)
            return child;
    return {};
}
juce::String ProjectSession::nextFolderId() const
{
    int highest = 0;
    for (const auto& existing : folders())
        highest = std::max(highest, existing.id.retainCharacters("0123456789").getIntValue());
    return "F" + juce::String(highest + 1);
}
std::vector<ProjectSession::FolderInfo> ProjectSession::folders() const
{
    std::vector<FolderInfo> result;
    auto list = edit->state.getChildWithName(trackFolder::list);
    if (!list.isValid()) return result;
    for (auto child : list)
    {
        if (!child.hasType(trackFolder::folder)) continue;
        FolderInfo info;
        info.id = child[trackFolder::id].toString();
        info.name = child[trackFolder::name].toString();
        info.parent = child[trackFolder::parent].toString();
        const auto argb = static_cast<juce::uint32>(static_cast<juce::int64>(child[trackFolder::colour]));
        if (argb != 0) info.colour = juce::Colour(argb);
        const auto busID = child[trackFolder::bus].toString();
        if (busID.isNotEmpty())
            for (auto* track : channelTracks(*edit))
                if (track->state[te::IDs::id].toString() == busID) info.bus = track->state;
        if (info.id.isNotEmpty()) result.push_back(info);
    }
    return result;
}
ProjectSession::FolderInfo ProjectSession::folder(const juce::String& id) const
{
    for (const auto& candidate : folders())
        if (candidate.id == id) return candidate;
    return {};
}
juce::String ProjectSession::trackFolder(const juce::ValueTree& identity) const
{
    if (auto* track = channelOf(identity)) return track->state[trackFolder::trackProperty].toString();
    return {};
}
std::vector<juce::ValueTree> ProjectSession::folderTracks(const juce::String& id) const
{
    std::vector<juce::ValueTree> result;
    if (id.isEmpty()) return result;
    for (auto* track : channelTracks(*edit))
        if (track->state[trackFolder::trackProperty].toString() == id) result.push_back(track->state);
    return result;
}
std::vector<juce::ValueTree> ProjectSession::folderTracksDeep(const juce::String& id) const
{
    std::vector<juce::ValueTree> result;
    if (id.isEmpty()) return result;
    for (auto* track : channelTracks(*edit))
    {
        // Folder channels are handled by their own conversion, never as members.
        if (trackRole::read(track->state) == TrackRole::bus) continue;
        for (auto current = track->state[trackFolder::trackProperty].toString();
             current.isNotEmpty(); current = folder(current).parent)
            if (current == id)
            {
                result.push_back(track->state);
                break;
            }
    }
    return result;
}
ProjectSession::MixerLayout ProjectSession::mixerLayout(const juce::String& filter) const
{
    MixerLayout layout;
    const auto all = folders();
    const auto path = [&](juce::String id)
    {
        juce::StringArray chain;
        for (; id.isNotEmpty() && !chain.contains(id); id = folder(id).parent) chain.insert(0, id);
        return chain;
    };
    const bool filtering = filter.isNotEmpty();
    // The mixer's own disclosure, never the arrangement's; a search shows every enclosing folder open.
    const auto collapsedAt = [&](const juce::StringArray& chain)
    {
        if (filtering) return -1;
        for (int i = 0; i < chain.size(); ++i)
            if (mixerFolderCollapsed(chain[i])) return i;
        return -1;
    };
    std::map<juce::String, juce::ValueTree> busOf;
    for (const auto& definition : all)
        if (definition.hasBus() && !trackHidden(definition.bus)) busOf[definition.id] = definition.bus;
    juce::StringArray placed;
    // Opens each folder of the chain once: a bus folder's bus leads its members.
    const auto open = [&](const juce::StringArray& chain)
    {
        for (int i = 0; i < chain.size(); ++i)
        {
            juce::StringArray prefix;
            for (int j = 0; j <= i; ++j) prefix.add(chain[j]);
            const auto key = prefix.joinIntoString("/");
            if (placed.contains(key)) continue;
            placed.add(key);
            const auto bus = busOf.find(chain[i]);
            if (bus != busOf.end()) layout.bank.push_back({ bus->second, prefix });
            // A collapsed visual folder (or one without visible members) stands as one placeholder.
            else if (i == chain.size() - 1 && collapsedAt(prefix) == i) layout.bank.push_back({ {}, prefix });
        }
    };
    std::vector<std::pair<int, juce::ValueTree>> dock;
    for (auto* track : channelTracks(*edit))
    {
        const auto identity = track->state;
        const auto role = trackRole::read(identity);
        if (trackRole::isPinned(role) ? trackHidden(identity)
            : filtering ? !trackFilter::matches(trackName(identity), filter) : trackHidden(identity)) continue;
        if (trackRole::isPinned(role))
        {
            if (std::any_of(busOf.begin(), busOf.end(), [&](const auto& entry) { return entry.second == identity; })) continue;
            // FX returns, then buses, then the master: the reference order of the dock.
            dock.emplace_back(role == TrackRole::fx ? 0 : role == TrackRole::bus ? 1 : 2, identity);
            continue;
        }
        const auto chain = path(identity[trackFolder::trackProperty].toString());
        if (const auto collapsed = collapsedAt(chain); collapsed >= 0)
        {
            juce::StringArray shown;
            for (int i = 0; i <= collapsed; ++i) shown.add(chain[i]);
            open(shown);
            continue;
        }
        open(chain);
        layout.bank.push_back({ identity, chain });
    }
    // shortcut: an empty folder's column closes the bank instead of sitting beside its parent's
    // members; place it in arrangement order if nested empty folders become common.
    for (const auto& definition : all)
    {
        if (filtering) break; // a search shows only the folders that enclose a match
        const auto chain = path(definition.id);
        const auto collapsed = collapsedAt(chain);
        if (collapsed >= 0 && collapsed < chain.size() - 1) continue;
        bool present = false;
        for (const auto& column : layout.bank)
            if (column.folders.contains(definition.id)) present = true;
        if (present) continue;
        open(chain);
        if (!busOf.count(definition.id) && collapsed < 0) layout.bank.push_back({ {}, chain });
    }
    std::stable_sort(dock.begin(), dock.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    for (const auto& entry : dock) layout.dock.push_back(entry.second);
    return layout;
}
std::vector<juce::String> ProjectSession::childFolders(const juce::String& id) const
{
    std::vector<juce::String> result;
    for (const auto& candidate : folders())
        if (!id.isEmpty() && candidate.parent == id) result.push_back(candidate.id);
    return result;
}
bool ProjectSession::folderIsAncestor(const juce::String& candidate, const juce::String& id) const
{
    // Walks upwards from `id`: true when `candidate` is one of its parents.
    for (auto current = folder(id).parent; current.isNotEmpty(); current = folder(current).parent)
        if (current == candidate) return true;
    return false;
}
juce::Result ProjectSession::createFolder(const juce::String& name, const std::vector<juce::ValueTree>& members)
{
    const auto trimmed = name.trim();
    if (trimmed.isEmpty()) return juce::Result::fail("Enter a folder name.");
    juce::Array<te::AudioTrack*> targets;
    for (const auto& identity : members)
    {
        auto* track = resolveTrack(identity);
        if (track == nullptr) return juce::Result::fail("A selected track no longer exists.");
        if (trackRole::read(track->state) == TrackRole::bus)
            return juce::Result::fail("A bus channel is already a folder channel and cannot be folded again.");
        if (trackRole::isPinned(trackRole::read(track->state)))
            return juce::Result::fail("The master and pinned channels live outside folders.");
        targets.addIfNotAlreadyThere(track);
    }
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("New folder");
    auto list = folderList(true);
    const auto folderID = nextFolderId();
    juce::ValueTree definition(trackFolder::folder);
    definition.setProperty(trackFolder::id, folderID, nullptr);
    definition.setProperty(trackFolder::name, trimmed, nullptr);
    list.addChild(definition, -1, &history);
    for (auto* track : targets)
        track->state.setProperty(trackFolder::trackProperty, folderID, &history);
    modified = true;
    selectedFolderID = folderID;
    return juce::Result::ok();
}
juce::Result ProjectSession::renameFolder(const juce::String& id, const juce::String& name)
{
    auto definition = findFolderTree(id);
    const auto trimmed = name.trim();
    if (!definition.isValid()) return juce::Result::fail("Folder no longer exists.");
    if (trimmed.isEmpty()) return juce::Result::fail("Enter a folder name.");
    if (definition[trackFolder::name].toString() == trimmed) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Rename folder");
    definition.setProperty(trackFolder::name, trimmed, &history);
    // A bus folder's bus channel carries the same name so the mixer stays readable.
    if (const auto info = folder(id); info.hasBus())
        if (auto* busTrack = resolveTrack(info.bus))
            busTrack->setName(trimmed);
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::setFolderColour(const juce::String& id, juce::Colour colour)
{
    auto definition = findFolderTree(id);
    if (!definition.isValid()) return juce::Result::fail("Folder no longer exists.");
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Folder colour");
    definition.setProperty(trackFolder::colour, static_cast<juce::int64>(colour.getARGB()), &history);
    if (const auto info = folder(id); info.hasBus())
        if (auto* busTrack = resolveTrack(info.bus)) busTrack->setColour(colour);
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::setFolderParent(const juce::String& id, const juce::String& parent)
{
    auto definition = findFolderTree(id);
    if (!definition.isValid()) return juce::Result::fail("Folder no longer exists.");
    if (!parent.isEmpty())
    {
        if (!findFolderTree(parent).isValid()) return juce::Result::fail("Target folder no longer exists.");
        if (parent == id || folderIsAncestor(id, parent))
            return juce::Result::fail("That nesting would create a folder cycle and was rejected.");
    }
    if (definition[trackFolder::parent].toString() == parent) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Nest folder");
    if (parent.isEmpty()) definition.removeProperty(trackFolder::parent, &history);
    else definition.setProperty(trackFolder::parent, parent, &history);
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::placeTrack(const juce::ValueTree& identity, int beforeTrackIndex, const juce::String& folderID)
{
    auto* track = resolveTrack(identity);
    if (track == nullptr) return juce::Result::fail("Track no longer exists.");
    if (trackRole::read(track->state) == TrackRole::bus)
        return juce::Result::fail("A bus channel already stands for its folder and cannot be dragged.");
    if (trackRole::isPinned(trackRole::read(track->state)))
        return juce::Result::fail("Pinned channels keep their place at the bottom and cannot be moved into a folder.");
    FolderInfo destination;
    if (folderID.isNotEmpty())
    {
        destination = folder(folderID);
        if (destination.id.isEmpty()) return juce::Result::fail("Folder no longer exists.");
    }
    te::AudioTrack* destinationBus = destination.hasBus() ? resolveTrack(destination.bus) : nullptr;
    if (destination.hasBus() && destinationBus == nullptr)
        return juce::Result::fail("The folder bus channel is missing.");
    if (destinationBus != nullptr && routingWouldCycle(*track, *destinationBus))
        return juce::Result::fail("That would create a feedback loop and was rejected.");
    juce::Array<te::AudioTrack*> tracks = channelTracks(*edit);
    const int from = tracks.indexOf(track);
    if (from < 0) return juce::Result::fail("Track no longer exists.");
    juce::Array<te::AudioTrack*> without = tracks;
    without.remove(from);
    const int insertAt = std::clamp(beforeTrackIndex > from ? beforeTrackIndex - 1 : beforeTrackIndex,
        0, without.size());
    const auto currentFolder = track->state[trackFolder::trackProperty].toString();
    if (insertAt == from && currentFolder == folderID) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Move track in arrangement");
    // Membership (and, in a bus folder, routing) changes with the drop position.
    if (currentFolder != folderID)
    {
        if (folderID.isEmpty()) track->state.removeProperty(trackFolder::trackProperty, &history);
        else track->state.setProperty(trackFolder::trackProperty, folderID, &history);
        applyFolderRouting(*track, folderID, currentFolder);
    }
    if (insertAt != from)
    {
        if (insertAt == 0)
        {
            // Tracktion's insert point always names a preceding track, so moving to the very
            // top is a direct state move before the first TRACK child.
            auto parent = edit->state;
            const int current = parent.indexOf(track->state);
            int firstTrack = -1;
            for (int i = 0; i < parent.getNumChildren(); ++i)
                if (parent.getChild(i).hasType(te::IDs::TRACK)) { firstTrack = i; break; }
            if (current >= 0 && firstTrack >= 0) parent.moveChild(current, firstTrack, &history);
        }
        else edit->moveTrack(track, te::TrackInsertPoint(nullptr, without[insertAt - 1]));
    }
    reconcileRouting();
    modified = true;
    return juce::Result::ok();
}
juce::String ProjectSession::savedOutput(const juce::ValueTree& trackState, const juce::String& folderID) const
{
    auto definition = findFolderTree(folderID);
    if (!definition.isValid()) return {};
    auto log = definition.getChildWithName(trackFolder::routes);
    if (!log.isValid()) return {};
    const auto key = trackState[te::IDs::id].toString();
    for (auto entry : log)
        if (entry.hasType(trackFolder::route) && entry[trackFolder::routeTrack].toString() == key)
            return entry[trackFolder::routeOutput].toString();
    return {};
}
juce::String ProjectSession::savedOutputForChain(const juce::ValueTree& trackState, const juce::String& folderID) const
{
    // A channel inside a nested folder may have been routed by an ancestor folder's bus.
    for (auto current = folderID; current.isNotEmpty(); current = folder(current).parent)
        if (const auto saved = savedOutput(trackState, current); saved.isNotEmpty()) return saved;
    return {};
}
bool ProjectSession::folderChainHasBus(const juce::String& folderID) const
{
    for (auto current = folderID; current.isNotEmpty(); current = folder(current).parent)
        if (folder(current).hasBus()) return true;
    return false;
}
// Records the output a channel had before it was routed into the folder bus. Nothing is
// recorded when the channel already feeds that bus, so the original route is never lost.
void ProjectSession::rememberOutputForFolder(const juce::ValueTree& trackState, const juce::String& folderID,
                                            te::AudioTrack& track, te::AudioTrack& busTrack)
{
    if (track.getOutput().getDestinationTrack() == &busTrack) return;
    auto definition = findFolderTree(folderID);
    if (!definition.isValid()) return;
    auto& history = edit->getUndoManager();
    auto log = definition.getOrCreateChildWithName(trackFolder::routes, &history);
    juce::ValueTree entry(trackFolder::route);
    entry.setProperty(trackFolder::routeTrack, trackState[te::IDs::id].toString(), nullptr);
    // A track route is stored by identity. Tracktion numbers a saved track output ("track N"),
    // and those numbers shift whenever a channel is inserted or removed, so the number alone
    // could resolve to a different channel after the folder conversion and later edits.
    if (auto* destination = track.getOutput().getDestinationTrack())
    {
        entry.setProperty(trackFolder::routeOutput, trackFolder::savedTrackPrefix + destination->state[te::IDs::id].toString(), nullptr);
    }
    else
    {
        entry.setProperty(trackFolder::routeOutput,
            track.getOutput().state.getChildWithName(te::IDs::DEVICE).getProperty(te::IDs::name).toString(), nullptr);
    }
    auto existing = log.getChildWithProperty(trackFolder::routeTrack, entry[trackFolder::routeTrack]);
    if (existing.isValid()) log.removeChild(existing, &history);
    log.addChild(entry, -1, &history);
}
// Applies the routing implied by a channel's folder membership. The innermost enclosing
// bus folder wins, so nesting sums upwards; with no bus folder the channel regains the
// output it had before it was ever routed into a folder.
void ProjectSession::applyFolderRouting(te::AudioTrack& track, const juce::String& newFolder,
                                        const juce::String& oldFolder)
{
    juce::String busOwner;
    te::AudioTrack* bus = nullptr;
    for (auto current = newFolder; current.isNotEmpty() && bus == nullptr; current = folder(current).parent)
        if (const auto info = folder(current); info.hasBus())
            if (auto* candidate = resolveTrack(info.bus))
            {
                bus = candidate;
                busOwner = current;
            }
    if (bus != nullptr)
    {
        rememberOutputForFolder(track.state, busOwner, track, *bus);
        track.getOutput().setOutputToTrack(bus);
        track.getOutput().updateOutput();
        rememberOutputTrack(track, bus);
        return;
    }
    if (oldFolder.isEmpty() || newFolder == oldFolder) return;
    if (savedOutputForChain(track.state, oldFolder).isNotEmpty() || folderChainHasBus(oldFolder))
        restoreSavedOutput(track, oldFolder);
}
void ProjectSession::restoreSavedOutput(te::AudioTrack& track, const juce::String& folderID)
{
    const auto saved = savedOutputForChain(track.state, folderID);
    // A saved channel route is restored by identity, so inserting, moving or deleting channels
    // between the conversion and the drag-out cannot redirect it to a different channel.
    if (saved.startsWith(trackFolder::savedTrackPrefix))
    {
        te::AudioTrack* destination = nullptr;
        const auto id = saved.fromFirstOccurrenceOf(trackFolder::savedTrackPrefix, false, false);
        for (auto* candidate : channelTracks(*edit))
            if (candidate->state[te::IDs::id].toString() == id) destination = candidate;
        if (destination != nullptr && destination != &track)
        {
            track.getOutput().setOutputToTrack(destination);
            track.getOutput().updateOutput();
            rememberOutputTrack(track, destination);
            return;
        }
    }
    else if (!saved.isEmpty())
    {
        track.getOutput().setOutputToDeviceID(saved);
        track.getOutput().updateOutput();
        return;
    }
    // No usable saved route (or its channel is gone): the main output is the master.
    routeToMainOutput(track);
}
juce::Result ProjectSession::moveTracksToFolder(const std::vector<juce::ValueTree>& members, const juce::String& folderID)
{
    if (members.empty()) return juce::Result::fail("Select a track to move.");
    FolderInfo destination;
    if (folderID.isNotEmpty())
    {
        destination = folder(folderID);
        if (destination.id.isEmpty()) return juce::Result::fail("Folder no longer exists.");
    }
    juce::Array<te::AudioTrack*> targets;
    for (const auto& identity : members)
    {
        auto* track = resolveTrack(identity);
        if (track == nullptr) return juce::Result::fail("A selected track no longer exists.");
        if (trackRole::read(track->state) == TrackRole::bus)
            return juce::Result::fail("A bus channel is a folder channel and cannot be moved into a folder.");
        if (trackRole::isPinned(trackRole::read(track->state)))
            return juce::Result::fail("Pinned channels keep their place at the bottom and cannot be moved into a folder.");
        targets.addIfNotAlreadyThere(track);
    }
    // Validate every route change before mutating anything, so a rejected move is atomic.
    te::AudioTrack* destinationBus = nullptr;
    if (destination.hasBus()) destinationBus = resolveTrack(destination.bus);
    if (destination.hasBus() && destinationBus == nullptr)
        return juce::Result::fail("The folder bus channel is missing.");
    for (auto* track : targets)
        if (destinationBus != nullptr && routingWouldCycle(*track, *destinationBus))
            return juce::Result::fail("Moving \"" + track->getName()
                + "\" into this bus folder would create a feedback loop and was rejected.");
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Move tracks into folder");
    for (auto* track : targets)
    {
        const auto current = track->state[trackFolder::trackProperty].toString();
        if (current == folderID) continue;
        if (folderID.isEmpty()) track->state.removeProperty(trackFolder::trackProperty, &history);
        else track->state.setProperty(trackFolder::trackProperty, folderID, &history);
        applyFolderRouting(*track, folderID, current);
    }
    modified = true;
    return juce::Result::ok();
}
juce::String ProjectSession::folderOutputPreview(const juce::String& id) const
{
    const auto info = folder(id);
    if (info.id.isEmpty()) return "Folder no longer exists.";
    const auto members = folderTracksDeep(id);
    if (members.empty()) return "This folder has no member channels.";
    if (info.hasBus()) return "Already a bus folder: members feed \"" + trackName(info.bus) + "\".";
    juce::StringArray lines;
    for (const auto& identity : members)
        lines.add("  " + trackName(identity) + ": " + audioOutputName(identity) + " -> Bus \"" + info.name + "\"");
    return "These channel outputs will change:\n" + lines.joinIntoString("\n");
}
juce::Result ProjectSession::convertFolderToBus(const juce::String& id)
{
    auto info = folder(id);
    if (info.id.isEmpty()) return juce::Result::fail("Folder no longer exists.");
    if (info.hasBus()) return juce::Result::fail("This folder is already a bus folder.");
    const auto members = folderTracksDeep(id);
    if (members.empty()) return juce::Result::fail("Add channels to the folder before converting it to a bus.");
    // Reject the whole conversion before mutating anything when a member cannot be routed.
    for (const auto& identity : members)
        if (auto* track = resolveTrack(identity); track == nullptr)
            return juce::Result::fail("A folder member no longer exists.");
    stop();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Convert folder to bus");
    auto* busTrack = insertRoutingChannel(info.name, TrackRole::bus, info.colour);
    if (busTrack == nullptr) return juce::Result::fail("Unable to create the folder bus.");
    // Place the bus channel immediately before its first member so the header reads naturally.
    const auto allTracks = channelTracks(*edit);
    int firstIndex = allTracks.size();
    for (int i = 0; i < allTracks.size(); ++i)
        if (std::find(members.begin(), members.end(), allTracks[i]->state) != members.end())
        { firstIndex = std::min(firstIndex, i); break; }
    te::AudioTrack* preceding = firstIndex > 0 && firstIndex <= allTracks.size() ? allTracks[firstIndex - 1] : nullptr;
    edit->moveTrack(busTrack, te::TrackInsertPoint(nullptr, preceding));
    // Publish the bus first: every contained channel (including nested folder members)
    // then routes into it through the same membership rule used by drag and drop.
    auto definition = findFolderTree(id);
    definition.setProperty(trackFolder::bus, busTrack->state[te::IDs::id].toString(), &history);
    for (const auto& identity : members)
        if (auto* track = resolveTrack(identity))
            applyFolderRouting(*track, track->state[trackFolder::trackProperty].toString(), {});
    reconcileRouting();
    // A nested folder keeps summing upwards into its parent's bus.
    if (const auto parentFolder = folder(info.parent); parentFolder.hasBus())
        if (auto* parentBus = resolveTrack(parentFolder.bus))
        {
            busTrack->getOutput().setOutputToTrack(parentBus);
            busTrack->getOutput().updateOutput();
            rememberOutputTrack(*busTrack, parentBus);
        }
    modified = true;
    return juce::Result::ok();
}
juce::String ProjectSession::folderConversionConflicts(const juce::String& id) const
{
    const auto info = folder(id);
    if (info.id.isEmpty()) return "Folder no longer exists.";
    if (!info.hasBus()) return {};
    juce::StringArray conflicts;
    auto* busTrack = resolveTrack(info.bus);
    if (busTrack == nullptr) conflicts.add("Its bus channel is missing.");
    else
    {
        const auto members = folderTracksDeep(id);
        for (const auto& identity : members)
            if (auto* track = resolveTrack(identity); track != nullptr)
                if (track->getOutput().getDestinationTrack() != busTrack)
                    conflicts.add(track->getName() + " is now routed to " + audioOutputName(identity) + ".");
        // D93: a send into the bus would be lost with it, so it blocks the conversion like a route.
        if (auto* ret = findAuxReturn(*busTrack))
            for (auto* other : channelTracks(*edit))
                if (other != busTrack && findAuxSend(*other, auxBusOf(*ret)) != nullptr)
                    conflicts.add(other->getName() + " sends to the bus.");
        for (auto* plugin : busTrack->pluginList)
            if (dynamic_cast<te::VolumeAndPanPlugin*>(plugin) == nullptr
                && dynamic_cast<te::LevelMeterPlugin*>(plugin) == nullptr
                && dynamic_cast<te::VCAPlugin*>(plugin) == nullptr
                && dynamic_cast<te::TextPlugin*>(plugin) == nullptr
                // D93: every bus owns an aux return; it is routing, not a hosted effect.
                && dynamic_cast<te::AuxReturnPlugin*>(plugin) == nullptr)
            {
                conflicts.add("The bus channel hosts " + plugin->getName() + ".");
                break;
            }
        for (auto* other : channelTracks(*edit))
            if (other != busTrack && other->getOutput().getDestinationTrack() == busTrack
                && std::find(members.begin(), members.end(), other->state) == members.end())
                conflicts.add(other->getName() + " is also routed into the bus.");
    }
    for (const auto& child : childFolders(id))
        if (folder(child).hasBus()) conflicts.add("The nested folder \"" + folder(child).name + "\" has its own bus.");
    return conflicts.joinIntoString("\n");
}
juce::Result ProjectSession::convertFolderToVisual(const juce::String& id)
{
    auto info = folder(id);
    if (info.id.isEmpty()) return juce::Result::fail("Folder no longer exists.");
    if (!info.hasBus()) return juce::Result::fail("This folder has no bus to remove.");
    const auto conflicts = folderConversionConflicts(id);
    if (conflicts.isNotEmpty())
        return juce::Result::fail("Conversion back needs explicit handling:\n" + conflicts);
    auto* busTrack = resolveTrack(info.bus);
    if (busTrack == nullptr) return juce::Result::fail("Its bus channel is missing.");
    stop();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Convert bus folder to visual folder");
    const auto members = folderTracksDeep(id);
    // Withdraw the bus first, then every contained channel follows its remaining
    // membership: an enclosing bus folder, or the output it had before the conversion.
    auto definition = findFolderTree(id);
    definition.removeProperty(trackFolder::bus, &history);
    for (const auto& identity : members)
        if (auto* track = resolveTrack(identity))
        {
            const auto membership = track->state[trackFolder::trackProperty].toString();
            // A direct member keeps the same folder id, so it restores its saved output here.
            if (membership == id) restoreSavedOutput(*track, id);
            else applyFolderRouting(*track, membership, id);
        }
    auto log = definition.getChildWithName(trackFolder::routes);
    if (log.isValid()) definition.removeChild(log, &history);
    // Verified above: nothing else feeds this bus, so deleting it cuts no route silently.
    deleteTracksInTransaction({ info.bus }, false);
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::removeFolder(const juce::String& id)
{
    auto info = folder(id);
    if (info.id.isEmpty()) return juce::Result::fail("Folder no longer exists.");
    if (info.hasBus())
    {
        const auto converted = convertFolderToVisual(id);
        if (converted.failed()) return converted;
        info = folder(id);
    }
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Remove folder");
    for (const auto& identity : folderTracks(id))
        if (auto* track = resolveTrack(identity))
        {
            if (info.parent.isEmpty()) track->state.removeProperty(trackFolder::trackProperty, &history);
            else track->state.setProperty(trackFolder::trackProperty, info.parent, &history);
        }
    for (const auto& child : childFolders(id))
        if (auto childTree = findFolderTree(child); childTree.isValid())
        {
            if (info.parent.isEmpty()) childTree.removeProperty(trackFolder::parent, &history);
            else childTree.setProperty(trackFolder::parent, info.parent, &history);
        }
    if (auto definition = findFolderTree(id); definition.isValid())
        edit->state.getChildWithName(trackFolder::list).removeChild(definition, &history);
    if (selectedFolderID == id) selectedFolderID.clear();
    collapsedFolders.erase(id);
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::deleteFolderWithContents(const juce::String& id)
{
    auto info = folder(id);
    if (info.id.isEmpty()) return juce::Result::fail("Folder no longer exists.");
    // A bus folder would otherwise leave its bus channel behind: convert first, then delete.
    if (info.hasBus())
    {
        const auto converted = convertFolderToVisual(id);
        if (converted.failed()) return converted;
    }
    std::vector<juce::ValueTree> targets = folderTracks(id);
    for (const auto& child : childFolders(id))
        for (const auto& identity : folderTracks(child)) targets.push_back(identity);
    edit->getUndoManager().beginNewTransaction("Delete folder and contents");
    if (!targets.empty())
        if (auto result = deleteTracksInTransaction(targets, true); result.failed()) return result;
    if (auto definition = findFolderTree(id); definition.isValid())
        edit->state.getChildWithName(trackFolder::list).removeChild(definition, &edit->getUndoManager());
    for (const auto& child : childFolders(id))
        if (auto childTree = findFolderTree(child); childTree.isValid())
            edit->state.getChildWithName(trackFolder::list).removeChild(childTree, &edit->getUndoManager());
    if (selectedFolderID == id) selectedFolderID.clear();
    collapsedFolders.erase(id);
    restoreSelection();
    modified = true;
    return juce::Result::ok();
}
int ProjectSession::folderHeight(const juce::String& id) const
{
    // Same validation as a channel height; a new folder starts at the Normal preset.
    const auto value = findFolderTree(id)[trackHeight::property].toString().getIntValue();
    return value >= trackHeight::minimum && value <= trackHeight::maximum ? value : trackHeight::normal;
}
juce::Result ProjectSession::setFolderHeight(const juce::String& id, int height)
{
    auto definition = findFolderTree(id);
    if (!definition.isValid()) return juce::Result::fail("Folder no longer exists.");
    if (height < trackHeight::minimum || height > trackHeight::maximum)
        return juce::Result::fail("Track height is outside the supported range.");
    if (folderHeight(id) == height) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Resize folder");
    definition.setProperty(trackHeight::property, height, &history);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}
bool ProjectSession::trackHidden(const juce::ValueTree& identity) const
{
    return identity[trackFolder::trackHidden].toString().getIntValue() != 0;
}
juce::Result ProjectSession::setTracksHidden(const std::vector<juce::ValueTree>& tracks, bool hidden)
{
    std::vector<te::AudioTrack*> changes;
    for (const auto& identity : tracks)
    {
        auto* track = resolveTrack(identity);
        if (track == nullptr) return juce::Result::fail("Track no longer exists.");
        if (trackHidden(track->state) != hidden) changes.push_back(track);
    }
    if (changes.empty()) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(hidden ? "Hide tracks" : "Show tracks");
    for (auto* track : changes)
    {
        if (hidden) track->state.setProperty(trackFolder::trackHidden, 1, &history);
        else track->state.removeProperty(trackFolder::trackHidden, &history);
    }
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}
std::vector<ProjectSession::ViewPreset> ProjectSession::viewPresets() const
{
    std::vector<ViewPreset> result;
    for (const auto& child : edit->state.getChildWithName(trackFolder::presets))
    {
        const auto slot = child[trackFolder::slot].toString().getIntValue();
        if (child.hasType(trackFolder::preset) && slot >= 1 && slot <= viewPresetCount)
            result.push_back({ slot, child[trackFolder::name].toString() });
    }
    std::sort(result.begin(), result.end(), [](const auto& a, const auto& b) { return a.slot < b.slot; });
    return result;
}
juce::Result ProjectSession::saveViewPreset(int slot, const juce::String& name)
{
    if (slot < 1 || slot > viewPresetCount) return juce::Result::fail("View presets are numbered 1 to 10.");
    const auto trimmed = name.trim();
    if (trimmed.isEmpty()) return juce::Result::fail("Enter a view preset name.");
    juce::StringArray hidden, collapsed;
    for (auto* track : channelTracks(*edit))
        if (trackHidden(track->state)) hidden.add(track->state[te::IDs::id].toString());
    for (const auto& id : collapsedFolders) collapsed.add(id);
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Save view preset");
    auto list = edit->state.getOrCreateChildWithName(trackFolder::presets, &history);
    for (const auto& child : list)
        if (child[trackFolder::slot].toString().getIntValue() == slot) { list.removeChild(child, &history); break; }
    juce::ValueTree preset(trackFolder::preset);
    preset.setProperty(trackFolder::slot, slot, nullptr);
    preset.setProperty(trackFolder::name, trimmed, nullptr);
    preset.setProperty(trackFolder::hidden, hidden.joinIntoString(" "), nullptr);
    preset.setProperty(trackFolder::collapsed, collapsed.joinIntoString(" "), nullptr);
    list.addChild(preset, -1, &history);
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}
juce::Result ProjectSession::recallViewPreset(int slot)
{
    juce::ValueTree preset;
    for (const auto& child : edit->state.getChildWithName(trackFolder::presets))
        if (child[trackFolder::slot].toString().getIntValue() == slot) preset = child;
    if (!preset.isValid()) return juce::Result::fail("View preset " + juce::String(slot) + " is empty.");
    // Channels added after the preset was saved stay visible; ids that no longer exist are ignored.
    const auto hidden = juce::StringArray::fromTokens(preset[trackFolder::hidden].toString(), " ", {});
    std::vector<juce::ValueTree> hide, show;
    for (auto* track : channelTracks(*edit))
        (hidden.contains(track->state[te::IDs::id].toString()) ? hide : show).push_back(track->state);
    collapsedFolders.clear();
    for (const auto& id : juce::StringArray::fromTokens(preset[trackFolder::collapsed].toString(), " ", {}))
        if (findFolderTree(id).isValid()) collapsedFolders.insert(id);
    std::vector<te::AudioTrack*> changes;
    for (const auto& identity : hide) if (!trackHidden(identity)) changes.push_back(resolveTrack(identity));
    for (const auto& identity : show) if (trackHidden(identity)) changes.push_back(resolveTrack(identity));
    if (changes.empty()) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction("Recall view preset");
    for (auto* track : changes)
    {
        if (trackHidden(track->state)) track->state.removeProperty(trackFolder::trackHidden, &history);
        else track->state.setProperty(trackFolder::trackHidden, 1, &history);
    }
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}
bool ProjectSession::pinnedTop(const juce::ValueTree& identity) const
{
    return identity[trackFolder::trackPinnedTop].toString().getIntValue() != 0
        && identity[trackFolder::trackProperty].toString().isEmpty() && !trackRole::isPinned(trackRole::read(identity));
}
bool ProjectSession::folderPinnedTop(const juce::String& id) const
{
    const auto definition = findFolderTree(id);
    return definition.isValid() && definition[trackFolder::parent].toString().isEmpty()
        && definition[trackFolder::pinnedTop].toString().getIntValue() != 0;
}
juce::Result ProjectSession::setPinnedTop(const std::vector<juce::ValueTree>& tracks, const std::vector<juce::String>& folderIDs, bool pinned)
{
    std::vector<juce::ValueTree> changes;
    for (const auto& identity : tracks)
    {
        auto* track = resolveTrack(identity);
        if (track == nullptr) return juce::Result::fail("Track no longer exists.");
        if (trackRole::isPinned(trackRole::read(track->state)))
            return juce::Result::fail("Buses, FX returns and the master stay in the bottom block.");
        if (track->state[trackFolder::trackProperty].toString().isNotEmpty())
            return juce::Result::fail("A folder member follows its folder: pin the folder instead.");
        if (pinnedTop(track->state) != pinned) changes.push_back(track->state);
    }
    for (const auto& id : folderIDs)
    {
        const auto definition = findFolderTree(id);
        if (!definition.isValid()) return juce::Result::fail("Folder no longer exists.");
        if (definition[trackFolder::parent].toString().isNotEmpty())
            return juce::Result::fail("A nested folder follows its parent: pin the outer folder instead.");
        if (folderPinnedTop(id) != pinned) changes.push_back(definition);
    }
    if (changes.empty()) return juce::Result::ok();
    auto& history = edit->getUndoManager();
    history.beginNewTransaction(pinned ? "Pin to top" : "Unpin from top");
    for (auto tree : changes)
    {
        const auto& property = tree.hasType(trackFolder::folder) ? trackFolder::pinnedTop : trackFolder::trackPinnedTop;
        if (pinned) tree.setProperty(property, 1, &history);
        else tree.removeProperty(property, &history);
    }
    history.beginNewTransaction();
    modified = true;
    return juce::Result::ok();
}
bool ProjectSession::folderCollapsed(const juce::String& id) const { return collapsedFolders.count(id) > 0; }
void ProjectSession::setFolderCollapsed(const juce::String& id, bool collapsed)
{
    // View state only: never dirties the document and never enters undo history.
    if (id.isEmpty()) return;
    if (collapsed) collapsedFolders.insert(id);
    else collapsedFolders.erase(id);
}
void ProjectSession::selectFolder(const juce::String& id)
{
    const auto before = selectedTrackIdentity();
    const bool folderBefore = selectedFolderID.isNotEmpty();
    selectedFolderID = id;
    refreshAutoMonitoringAfterSelection(before, folderBefore);
}
juce::String ProjectSession::folderTarget() const
{
    if (selectedFolderID.isNotEmpty() && folder(selectedFolderID).id.isNotEmpty()) return selectedFolderID;
    for (const auto& identity : trackSelection)
        if (const auto id = trackFolder(identity); id.isNotEmpty()) return id;
    if (const auto id = trackFolder(activeTrack); id.isNotEmpty()) return id;
    return {};
}
void ProjectSession::clearTrackSelection()
{
    trackSelection.clear();
    activeTrack = {};
    trackAnchor = {};
}

// ---------------------------------------------------------------------------
// Marker lanes and markers (D45)
//
// Markers are Tracktion MarkerClips on the edit's one marker track (Tracktion keeps exactly one and
// names it itself), so the composer's lanes are a list on the edit root and each marker carries the
// id of its lane. A point marker is a clip with a nominal one-beat length: Tracktion drops
// zero-length clips when it loads an edit.
// ---------------------------------------------------------------------------

std::vector<marker::Lane> ProjectSession::markerLanes() const
{
    std::vector<marker::Lane> lanes;
    if (!edit) return lanes;
    for (auto child : edit->state.getChildWithName(markerLaneList))
        if (child.hasType(markerLaneItem))
        {
            const auto argb = static_cast<juce::uint32>(static_cast<juce::int64>(child[markerColour]));
            lanes.push_back({ child[markerLaneId].toString(), child[markerLaneName].toString(),
                              argb != 0 ? juce::Colour(argb) : juce::Colour() });
        }
    return lanes;
}

std::vector<marker::Marker> ProjectSession::markers() const
{
    std::vector<marker::Marker> result;
    if (!edit) return result;
    if (auto* track = edit->getMarkerTrack())
        for (auto* item : track->getClips())
            if (auto* found = dynamic_cast<te::MarkerClip*>(item))
            {
                marker::Marker m;
                m.id = found->getMarkerID();
                m.name = found->getName();
                m.lane = found->state[markerLane].toString();
                const auto argb = static_cast<juce::uint32>(static_cast<juce::int64>(found->state[markerColour]));
                m.colour = argb != 0 ? juce::Colour(argb) : juce::Colour();
                const auto time = found->getPosition().time;
                m.start = edit->tempoSequence.toBeats(time.getStart()).inBeats();
                m.range = !static_cast<bool>(found->state[markerPoint]);
                m.end = m.range ? edit->tempoSequence.toBeats(time.getEnd()).inBeats() : m.start;
                m.locked = found->isSyncAbsolute();
                result.push_back(m);
            }
    return marker::sorted(result);
}

std::optional<marker::Marker> ProjectSession::markerById(int id) const
{
    for (const auto& m : markers())
        if (m.id == id) return m;
    return {};
}

te::MarkerClip* ProjectSession::markerClip(int id) const
{
    if (auto* track = edit ? edit->getMarkerTrack() : nullptr)
        for (auto* item : track->getClips())
            if (auto* found = dynamic_cast<te::MarkerClip*>(item); found && found->getMarkerID() == id) return found;
    return nullptr;
}

juce::Result ProjectSession::addMarkerLane(const juce::String& name, juce::String* createdId)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    if (name.trim().isEmpty()) return juce::Result::fail("A marker track needs a name.");
    edit->getUndoManager().beginNewTransaction("Add marker track");
    const auto id = appendMarkerLane(name);
    if (createdId) *createdId = id;
    return juce::Result::ok();
}

juce::String ProjectSession::appendMarkerLane(const juce::String& name)
{
    int highest = 0;
    for (const auto& lane : markerLanes()) highest = std::max(highest, lane.id.retainCharacters("0123456789").getIntValue());
    const auto id = "L" + juce::String(highest + 1);
    auto& undo = edit->getUndoManager();
    auto list = edit->state.getOrCreateChildWithName(markerLaneList, &undo);
    list.appendChild(juce::ValueTree(markerLaneItem, { { markerLaneId, id }, { markerLaneName, name.trim() } }), &undo);
    modified = true;
    return id;
}

juce::Result ProjectSession::renameMarkerLane(const juce::String& lane, const juce::String& name)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    const auto trimmed = name.trim();
    if (trimmed.isEmpty()) return juce::Result::fail("A marker track needs a name.");
    auto item = edit->state.getChildWithName(markerLaneList).getChildWithProperty(markerLaneId, lane);
    if (!item.isValid()) return juce::Result::fail("That marker track no longer exists.");
    if (item[markerLaneName].toString() == trimmed) return juce::Result::ok();
    edit->getUndoManager().beginNewTransaction("Rename marker track");
    item.setProperty(markerLaneName, trimmed, &edit->getUndoManager());
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::setMarkerLaneColour(const juce::String& lane, juce::Colour colour)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    auto item = edit->state.getChildWithName(markerLaneList).getChildWithProperty(markerLaneId, lane);
    if (!item.isValid()) return juce::Result::fail("That marker track no longer exists.");
    const auto argb = colour.isTransparent() ? juce::var() : juce::var(static_cast<juce::int64>(colour.getARGB()));
    if (item[markerColour] == argb) return juce::Result::ok();
    auto& undo = edit->getUndoManager();
    undo.beginNewTransaction(colour.isTransparent() ? "Reset marker track colour" : "Marker track colour");
    if (colour.isTransparent()) item.removeProperty(markerColour, &undo);
    else item.setProperty(markerColour, argb, &undo);
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::moveMarkerLane(const juce::String& lane, int delta)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    auto list = edit->state.getChildWithName(markerLaneList);
    const int index = list.indexOf(list.getChildWithProperty(markerLaneId, lane));
    if (index < 0) return juce::Result::fail("That marker track no longer exists.");
    const int target = std::clamp(index + delta, 0, list.getNumChildren() - 1);
    if (target == index) return juce::Result::ok();
    edit->getUndoManager().beginNewTransaction("Move marker track");
    list.moveChild(index, target, &edit->getUndoManager());
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::removeMarkerLane(const juce::String& lane)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    auto list = edit->state.getChildWithName(markerLaneList);
    auto item = list.getChildWithProperty(markerLaneId, lane);
    if (!item.isValid()) return juce::Result::fail("That marker track no longer exists.");
    auto& undo = edit->getUndoManager();
    undo.beginNewTransaction("Delete marker track");
    for (const auto& m : markers())
        if (m.lane == lane)
            if (auto* found = markerClip(m.id)) found->removeFromParent();
    list.removeChild(item, &undo);
    markerLaneViews.erase(lane);
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::addMarker(const juce::String& lane, double start, double end, bool range, int* createdId)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    if (!std::isfinite(start) || start < 0 || !beatIsReachable(start) || (range && (!std::isfinite(end) || !beatIsReachable(end))))
        return juce::Result::fail("The marker position is outside the project.");
    if (range && end <= start + marker::epsilon) return juce::Result::fail("A range marker must end after it starts.");
    const auto lanes = markerLanes();
    juce::String target = lane.isNotEmpty() ? lane : lanes.empty() ? juce::String() : lanes.front().id;
    if (lane.isNotEmpty() && std::none_of(lanes.begin(), lanes.end(), [&lane](const marker::Lane& l) { return l.id == lane; }))
        return juce::Result::fail("That marker track no longer exists.");
    auto& undo = edit->getUndoManager();
    undo.beginNewTransaction("Add marker");
    if (target.isEmpty()) target = appendMarkerLane("Markers");
    edit->ensureMarkerTrack();
    const int id = marker::firstFreeId(markers());
    const auto span = edit->tempoSequence.toTime(te::BeatRange { te::BeatPosition::fromBeats(start),
        te::BeatPosition::fromBeats(range ? end : start + 1.0) });
    auto* created = dynamic_cast<te::MarkerClip*>(edit->getMarkerTrack()->insertNewClip(te::TrackItem::Type::marker,
        "Marker " + juce::String(id), span, nullptr));
    if (!created) return juce::Result::fail("The marker could not be created.");
    created->setMarkerID(id);
    created->setName("Marker " + juce::String(id));
    created->setSyncType(te::Clip::syncBarsBeats);
    created->state.setProperty(markerLane, target, &undo);
    created->state.setProperty(markerPoint, !range, &undo);
    if (createdId) *createdId = id;
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::updateMarker(int original, const marker::Marker& changed, const juce::String& undoName)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    if (!markerClip(original)) return juce::Result::fail("That marker no longer exists.");
    if (changed.id < 1) return juce::Result::fail("A marker id must be a positive number.");
    if (changed.id != original && markerClip(changed.id))
        return juce::Result::fail("Marker id " + juce::String(changed.id) + " is already used.");
    return writeMarkers({ { original, changed } }, undoName);
}

juce::Result ProjectSession::updateMarkers(const std::vector<marker::Marker>& changed, const juce::String& undoName)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    std::vector<std::pair<int, marker::Marker>> writes;
    for (const auto& m : changed) writes.push_back({ m.id, m });
    return writeMarkers(writes, undoName);
}

juce::Result ProjectSession::writeMarkers(const std::vector<std::pair<int, marker::Marker>>& writes, const juce::String& undoName)
{
    const auto lanes = markerLanes();
    std::vector<std::pair<te::MarkerClip*, marker::Marker>> targets;
    for (const auto& [original, changed] : writes)
    {
        auto* found = markerClip(original);
        if (!found) return juce::Result::fail("That marker no longer exists.");
        if (changed.name.trim().isEmpty()) return juce::Result::fail("A marker needs a name.");
        if (std::none_of(lanes.begin(), lanes.end(), [&changed](const marker::Lane& l) { return l.id == changed.lane; }))
            return juce::Result::fail("That marker track no longer exists.");
        if (!std::isfinite(changed.start) || changed.start < 0 || !beatIsReachable(changed.start)
            || (changed.range && (!std::isfinite(changed.end) || !beatIsReachable(changed.end))))
            return juce::Result::fail("The marker position is outside the project.");
        if (changed.range && changed.end <= changed.start + marker::epsilon)
            return juce::Result::fail("A range marker must end after it starts.");
        if (const auto before = markerById(original); !before || *before != changed) targets.push_back({ found, changed });
    }
    if (targets.empty()) return juce::Result::ok();
    auto& undo = edit->getUndoManager();
    undo.beginNewTransaction(undoName);
    for (auto& [found, changed] : targets)
    {
        found->setMarkerID(changed.id);
        found->setName(changed.name.trim());
        found->setSyncType(changed.locked ? te::Clip::syncAbsolute : te::Clip::syncBarsBeats);
        found->state.setProperty(markerLane, changed.lane, &undo);
        found->state.setProperty(markerPoint, !changed.range, &undo);
        if (changed.colour.isTransparent()) found->state.removeProperty(markerColour, &undo);
        else found->state.setProperty(markerColour, static_cast<juce::int64>(changed.colour.getARGB()), &undo);
        found->setPosition({ edit->tempoSequence.toTime(te::BeatRange { te::BeatPosition::fromBeats(changed.start),
            te::BeatPosition::fromBeats(changed.range ? changed.end : changed.start + 1.0) }), te::TimeDuration() });
    }
    modified = true;
    return juce::Result::ok();
}

juce::Result ProjectSession::removeMarkers(const std::vector<int>& ids)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    std::vector<te::MarkerClip*> doomed;
    for (const auto id : ids)
        if (auto* found = markerClip(id)) doomed.push_back(found);
    if (doomed.empty()) return juce::Result::fail("Select a marker first.");
    edit->getUndoManager().beginNewTransaction(doomed.size() == 1 ? "Delete marker" : "Delete markers");
    for (auto* found : doomed) found->removeFromParent();
    modified = true;
    return juce::Result::ok();
}

int ProjectSession::markerLaneHeight(const juce::String& lane) const
{
    const auto found = markerLaneViews.find(lane);
    return found != markerLaneViews.end() ? found->second.height : marker::defaultHeight;
}
void ProjectSession::setMarkerLaneHeight(const juce::String& lane, int height)
{
    markerLaneViews[lane].height = std::clamp(height, marker::minimumHeight, marker::maximumHeight);
}
bool ProjectSession::markerLaneCollapsed(const juce::String& lane) const
{
    const auto found = markerLaneViews.find(lane);
    return found != markerLaneViews.end() && found->second.collapsed;
}
void ProjectSession::setMarkerLaneCollapsed(const juce::String& lane, bool collapsed)
{
    markerLaneViews[lane].collapsed = collapsed;
}

juce::Result ProjectSession::setLoopToMarkerRange(int id)
{
    const auto found = markerById(id);
    if (!found || !found->range) return juce::Result::fail("Choose a range marker to loop.");
    // D90: the marker sets the loop locators, so the loop stays there until they move or are cleared.
    if (auto result = setLocators(locator::Kind::loop, locator::Range { found->start, found->end }); result.failed()) return result;
    return setLooping(true);
}

namespace
{
const juce::Identifier loopStartId ("composerLoopStart"), loopEndId ("composerLoopEnd"),
    punchInId ("composerPunchIn"), punchOutId ("composerPunchOut"),
    projectStartId ("composerProjectStart"), projectEndId ("composerProjectEnd");
std::optional<composer::locator::Range> storedRange(const juce::ValueTree& state, const juce::Identifier& start, const juce::Identifier& end)
{
    if (!state.hasProperty(start) || !state.hasProperty(end)) return {};
    const composer::locator::Range range { state[start], state[end] };
    return range.valid() ? std::optional(range) : std::nullopt;
}
}
std::optional<locator::Range> ProjectSession::loopLocators() const
{
    return edit ? storedRange(edit->state, loopStartId, loopEndId) : std::nullopt;
}
std::optional<locator::Range> ProjectSession::punchRange() const
{
    return edit ? storedRange(edit->state, punchInId, punchOutId) : std::nullopt;
}
bool ProjectSession::projectEndFollowsContent() const { return !edit || !edit->state.hasProperty(projectEndId); }
locator::Range ProjectSession::projectRange() const
{
    locator::Range range;
    if (!edit) return range;
    range.start = std::max(0.0, static_cast<double>(edit->state.getProperty(projectStartId, 0.0)));
    if (!projectEndFollowsContent()) range.end = edit->state[projectEndId];
    else
    {
        // An empty project has no end, so nothing stops and nothing would render.
        // Asked on every ruler paint and transport tick: the parts' end is read again once the edit has changed.
        const auto contentEnd = [this] {
            double end = 0;
            for (const auto& part : parts()) end = std::max(end, part.start + part.length);
            return end;
        };
        if (!juce::MessageManager::existsAndIsCurrentThread()) range.end = std::max(range.start, contentEnd());
        else
        {
            if (const auto generation = editGeneration(); contentEndRead.first != generation) contentEndRead = { generation, contentEnd() };
            range.end = std::max(range.start, contentEndRead.second);
        }
    }
    return range;
}
juce::Result ProjectSession::setLocatorProperties(std::initializer_list<std::pair<juce::Identifier, juce::var>> values,
                                                  const juce::String& undoName)
{
    if (!edit) return juce::Result::fail("No composition is open.");
    bool changed = false;
    for (const auto& [id, value] : values)
        changed |= value.isVoid() ? edit->state.hasProperty(id) : edit->state[id] != value;
    if (!changed) return juce::Result::ok();
    edit->getUndoManager().beginNewTransaction(undoName);
    for (const auto& [id, value] : values)
    {
        if (value.isVoid()) edit->state.removeProperty(id, &edit->getUndoManager());
        else edit->state.setProperty(id, value, &edit->getUndoManager());
    }
    modified = true;
    if (loopEnabled) applyLoopRange();
    return juce::Result::ok();
}
juce::Result ProjectSession::setLocators(locator::Kind kind, std::optional<locator::Range> range)
{
    if (kind == locator::Kind::project)
    {
        if (!range) return setProjectEnd(std::nullopt);
        if (!range->valid() || !beatIsReachable(range->end)) return juce::Result::fail("The project end must come after its start.");
        return setLocatorProperties({ { projectStartId, range->start }, { projectEndId, range->end } }, "Set project range");
    }
    const bool loop = kind == locator::Kind::loop;
    if (range && (!range->valid() || !beatIsReachable(range->end)))
        return juce::Result::fail(loop ? "The loop end must come after its start." : "Punch out must come after punch in.");
    const auto& startId = loop ? loopStartId : punchInId;
    const auto& endId = loop ? loopEndId : punchOutId;
    return setLocatorProperties({ { startId, range ? juce::var(range->start) : juce::var() },
                                  { endId, range ? juce::var(range->end) : juce::var() } },
                                range ? (loop ? "Set loop" : "Set punch") : (loop ? "Clear loop" : "Clear punch"));
}
juce::Result ProjectSession::setProjectStart(double beat)
{
    const auto range = projectRange();
    // A start past the content end is refused; an empty project accepts any start.
    if (!beatIsReachable(beat) || (range.end > range.start && beat >= range.end))
        return juce::Result::fail("The project start must come before its end.");
    return setLocatorProperties({ { projectStartId, beat } }, "Set project start");
}
juce::Result ProjectSession::setProjectEnd(std::optional<double> beat)
{
    if (beat && (!beatIsReachable(*beat) || *beat <= projectRange().start))
        return juce::Result::fail("The project end must come after its start.");
    return setLocatorProperties({ { projectEndId, beat ? juce::var(*beat) : juce::var() } },
                                beat ? "Set project end" : "Project end follows content");
}
bool ProjectSession::stopAtProjectEnd()
{
    // D53: playlist playback ends after its last entry, not at the project end.
    if (!stopAtEnd || !edit || !isPlaying() || isRecording() || isLooping() || playlistOn) return false;
    const auto end = projectRange();
    if (!(end.end > end.start) || positionInBeats() < end.end) return false;
    stop();
    moveTransport(end.end);
    return true;
}
void ProjectSession::applyPunch()
{
    const auto range = *takePunch;
    takePunch.reset();
    auto* track = resolveTrack(recordingTrack);
    if (!track) return;
    // Joins the take's transaction: Stop has just committed it, and no other step has begun since.
    auto& undo = edit->getUndoManager();
    const auto existed = [](const std::vector<juce::ValueTree>& list, const juce::ValueTree& item)
    { return std::find(list.begin(), list.end(), item) != list.end(); };
    const auto in = edit->tempoSequence.toTime(te::BeatPosition::fromBeats(range.start));
    const auto out = edit->tempoSequence.toTime(te::BeatPosition::fromBeats(range.end));
    // A copy: removing an emptied part edits the track's own list.
    for (auto* item : juce::Array<te::Clip*>(track->getClips()))
        if (auto* midi = dynamic_cast<te::MidiClip*>(item))
        {
            const auto origin = midi->getContentStartBeat().inBeats();
            auto& sequence = midi->getSequence();
            for (auto* note : juce::Array<te::MidiNote*>(sequence.getNotes()))
            {
                if (existed(notesBeforeTake, note->state)) continue;
                const auto start = origin + note->getStartBeat().inBeats();
                if (start < range.start - 1.0e-9 || start >= range.end - 1.0e-9) sequence.removeNote(*note, &undo);
                else if (start + note->getLengthBeats().inBeats() > range.end)
                    note->setStartAndLength(note->getStartBeat(), te::BeatDuration::fromBeats(range.end - start), &undo);
            }
            // A part the take created keeps only the punch zone, or goes when nothing was punched in.
            if (existed(partsBeforeTake, midi->state)) continue;
            if (sequence.isEmpty()) { midi->removeFromParent(); continue; }
            // Like D37: move the bounds and shift the notes by the same amount, so the part keeps its
            // offset and every note keeps its absolute beat. A synced setStart would hide the trim in
            // the offset, which the editor and the previews do not read.
            const auto position = midi->getPosition();
            const auto start = std::max(position.getStart(), in), end = std::min(position.getEnd(), out);
            if (start == position.getStart() && end == position.getEnd()) continue;
            const auto contentStart = midi->getContentStartBeat().inBeats();
            midi->setPosition({ { start, end }, position.offset });
            const auto shift = edit->tempoSequence.toBeats(position.getStart()).inBeats() - edit->tempoSequence.toBeats(start).inBeats();
            if (std::abs(shift) > 1.0e-9) sequence.moveAllBeatPositions(te::BeatDuration::fromBeats(shift), &undo);
            takes::shift(midi->state, shift, &undo);
            moveRegionAutomation(*midi, contentStart - midi->getContentStartBeat().inBeats(), true, undo);
        }
}

// ---- D94: track presets --------------------------------------------------------------------------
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
