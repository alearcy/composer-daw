#pragma once
// Private to the files split from ProjectSession.cpp: helpers more than one of them uses.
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
// D45: marker lane list on the edit root and the composer properties on each MarkerClip.
inline const juce::Identifier markerLaneList ("COMPOSERMARKERLANES"), markerLaneItem ("LANE"),
    markerLaneId ("id"), markerLaneName ("name"), markerLaneHeightId ("height"), markerLaneCollapsedId ("collapsed"),
    markerLane ("composerLane"), markerPoint ("composerPoint"), markerColour ("composerColour");
// FX sends only: a D58 sidechain feed is never found, edited or removed through the sends API.
te::AuxSendPlugin* findAuxSend(te::AudioTrack& track, int bus);
te::AuxReturnPlugin* findAuxReturn(te::AudioTrack& track);
int auxBusOf(te::AuxReturnPlugin& ret);
// True when routing source into destination would close a feedback loop.
// D93: buses take sends too, so the walk follows outputs and aux sends together.
bool routingWouldCycle(te::AudioTrack& source, te::AudioTrack& destination);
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
// D59.3a, defined in ProjectSessionRacks.cpp and below: the Plugin slot's instrument rack, and a
// plugin added to a rack with the instrument cables (MIDI In -> it -> Out).
te::RackInstance* instrumentRackOf(te::AudioTrack&);
bool addToInstrumentRack(te::RackType&, te::Plugin&, juce::Point<float> at = { -1.0f, -1.0f });
void removeRack(te::Edit&, te::RackInstance&);
juce::String midiRoute(te::AudioTrack& track);
// Lowest aux bus number that no FX return or hidden sidechain bus owns yet.
int nextFreeAuxBus(te::Edit& edit);
te::RackInstance* instrumentRackOf(te::AudioTrack& track);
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
}
