#pragma once
#include <tracktion_engine/tracktion_engine.h>

// D61 channel primitive: the automatable mute. The M button stays Tracktion's track mute; this
// stage sits right after the fader and silences the channel while its "mute" parameter is on, so a
// Mute lane plays sample-accurately per block. It is created with the first Mute lane, persists with
// the track, and never appears among the inserts (they list external plugins and racks only).
// A 5 ms ramp keeps the switch click-free; no allocation, lock or I/O on the audio thread.
namespace composer::channelMute
{
inline constexpr const char* xmlTypeName = "composerChannelMute";
inline constexpr const char* stateProperty = "composerMuted";

class ChannelMutePlugin final : public tracktion::Plugin
{
public:
    explicit ChannelMutePlugin(tracktion::PluginCreationInfo info) : Plugin(info)
    {
        muteParameter = addParam("mute", "Mute", { 0.0f, 1.0f, 1.0f },
            [](float v) { return juce::String(v >= 0.5f ? "on" : "off"); },
            [](const juce::String& s) { return s.trim().equalsIgnoreCase("on") ? 1.0f : 0.0f; });
        muteParameter->attachToCurrentValue(muted);
    }
    ~ChannelMutePlugin() override
    {
        notifyListenersOfDeletion();
        muteParameter->detachFromCurrentValue();
    }

    static const char* getPluginName() { return "Channel Mute"; }
    static const char* getShortName() { return "Mute"; }
    juce::String getName() const override { return "Channel Mute"; }
    juce::String getPluginType() override { return xmlTypeName; }
    juce::String getSelectableDescription() override { return "Channel Mute Stage"; }
    bool canBeAddedToClip() override { return false; }
    bool canBeAddedToRack() override { return false; }
    bool takesMidiInput() override { return false; }
    bool producesAudioWhenNoAudioInput() override { return false; }
    BusLayout getBusses() const override { return BusLayout::singlePassThrough(); }

    void initialise(const tracktion::PluginInitialisationInfo& info) override
    {
        ramp.reset(info.sampleRate, 0.005);
        ramp.setCurrentAndTargetValue(gainFor(muteParameter->getCurrentValue()));
    }
    void deinitialise() override {}
    void reset() override { ramp.setCurrentAndTargetValue(gainFor(muteParameter->getCurrentValue())); }

    void applyToBuffer(const tracktion::PluginRenderContext& fc) override
    {
        auto* buffer = fc.destBuffer;
        if (buffer == nullptr || fc.bufferNumSamples <= 0) return;
        ramp.setTargetValue(gainFor(muteParameter->getCurrentValue()));
        if (!ramp.isSmoothing())
        {
            if (ramp.getCurrentValue() >= 1.0f) return;
            buffer->clear(fc.bufferStartSample, fc.bufferNumSamples);
            return;
        }
        for (int i = 0; i < fc.bufferNumSamples; ++i)
        {
            const auto gain = ramp.getNextValue();
            for (int c = 0; c < buffer->getNumChannels(); ++c)
                buffer->getWritePointer(c)[fc.bufferStartSample + i] *= gain;
        }
    }

    void restorePluginStateFromValueTree(const juce::ValueTree& v) override
    {
        tracktion::copyPropertiesToCachedValues(v, muted);
    }

    tracktion::AutomatableParameter::Ptr muteParameter;

private:
    static float gainFor(float mute) { return mute >= 0.5f ? 0.0f : 1.0f; }
    juce::CachedValue<float> muted { state, stateProperty, getUndoManager(), 0.0f };
    juce::SmoothedValue<float> ramp { 1.0f };
};
}
