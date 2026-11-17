#pragma once
#include <tracktion_engine/tracktion_engine.h>
#include "TrackRouting.h"

namespace composer
{
// Message-thread / graph-construction only. Never evaluated by the audio callback.
// Querying CoreAudio channel names performs synchronous driver IPC. Capture once
// when configuration changes, not per input, per track or per UI refresh.
struct AudioInputSnapshot
{
    explicit AudioInputSnapshot(juce::AudioDeviceManager& manager)
    {
        if (auto* device = manager.getCurrentAudioDevice(); device && device->isOpen())
        {
            names = device->getInputChannelNames();
            active = device->getActiveInputChannels();
            type = manager.getCurrentAudioDeviceType();
            deviceName = manager.getAudioDeviceSetup().inputDeviceName;
        }
    }
    juce::StringArray names;
    juce::BigInteger active;
    juce::String type, deviceName;
};
// Tracktion's wavein ID hashes channel labels alone, so it cannot identify hardware.
inline juce::String audioInputKey(tracktion::WaveInputDevice& input, const AudioInputSnapshot& snapshot)
{
    if (!input.isEnabled()) return {};
    juce::Array<juce::var> key;
    key.add(snapshot.type);
    key.add(snapshot.deviceName);
    key.add(input.getDeviceID());
    for (const auto& channel : input.getChannels())
    {
        const auto index = channel.indexInDevice;
        if (!juce::isPositiveAndBelow(index, snapshot.names.size()) || !snapshot.active[index]) return {};
        key.add(index); key.add(snapshot.names[index]);
    }
    if (input.getChannels().size() < 1 || input.getChannels().size() > 2) return {};
    return juce::JSON::toString(juce::var(key), true);
}
inline juce::String audioInputKey(tracktion::WaveInputDevice& input)
{
    return audioInputKey(input, AudioInputSnapshot(input.engine.getDeviceManager().deviceManager));
}
inline bool audioInputMatches(tracktion::InputDeviceInstance& input, tracktion::AudioTrack& track)
{
    if (input.owner.getDeviceType() != tracktion::InputDevice::waveDevice) return true;
    auto* wave = dynamic_cast<tracktion::WaveInputDevice*>(&input.owner);
    const auto saved = track.state["composerAudioInput"].toString();
    // D100: only an audio track hears its physical input; a MIDI track keeps an older route inactive.
    return wave && composer::trackKind::isAudio(track.state) && saved.isNotEmpty() && static_cast<bool>(track.state["composerAudioMonitor"])
        && audioInputKey(*wave) == saved;
}
}
