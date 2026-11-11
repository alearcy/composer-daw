#pragma once
#include <tracktion_engine/tracktion_engine.h>

// D25 channel primitive: a project-local input-trim gain stage.
//
// It is deliberately NOT one of the shipped effects and it is not the track fader. The channel
// signal order is: input (MIDI instrument audio, physical input or aux-return sum) -> trim ->
// serial effect inserts -> pan/fader -> level meter -> sends/output. Trim therefore colours any
// insert that follows it, which is what "input gain before inserts" means for a composer.
//
// Tracktion's own VolumeAndPanPlugin cannot host a trim stage: it is a fader-law parameter limited
// to +6 dB, and AudioTrack::getVolumePlugin() resolves to the fader. This stage owns its own
// decibel range (-24...+24 dB), its own 20 ms ramp and a single state property, so it stays a
// plain audio-thread node with no allocation, lock or I/O in applyToBuffer().
namespace composer::inputTrim
{
inline constexpr const char* xmlTypeName = "composerInputTrim";
inline constexpr const char* stateProperty = "composerTrimDb";
inline constexpr double minimumDb = -24.0, maximumDb = 24.0;

class InputTrimPlugin final : public tracktion::Plugin
{
public:
    using Plugin::Plugin;

    static const char* getPluginName() { return "Input Trim"; }
    static const char* getShortName() { return "Trim"; }

    juce::String getName() const override { return "Input Trim"; }
    juce::String getPluginType() override { return xmlTypeName; }
    juce::String getSelectableDescription() override { return "Input Trim Gain Stage"; }
    bool canBeAddedToClip() override { return false; }
    bool canBeAddedToRack() override { return false; }
    bool takesMidiInput() override { return false; }
    bool producesAudioWhenNoAudioInput() override { return false; }
    BusLayout getBusses() const override { return BusLayout::singlePassThrough(); }

    // Trim is not an automation target: the inspector owns one undoable value change per gesture.
    double getTrimDb() const { return static_cast<double>(trimDb.get()); }

    void setTrimDb(double db)
    {
        trimDb = static_cast<float>(juce::jlimit(minimumDb, maximumDb, db));
        updateTargetGain();
    }

    void initialise(const tracktion::PluginInitialisationInfo& info) override
    {
        gain.reset(info.sampleRate, 0.02);
        gain.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(static_cast<float>(getTrimDb())));
    }

    void deinitialise() override { gain.setCurrentAndTargetValue(1.0f); }
    void reset() override { gain.setCurrentAndTargetValue(juce::Decibels::decibelsToGain(static_cast<float>(getTrimDb()))); }

    void applyToBuffer(const tracktion::PluginRenderContext& fc) override
    {
        if (fc.destBuffer == nullptr || fc.bufferNumSamples <= 0) return;
        auto& buffer = *fc.destBuffer;
        const int start = fc.bufferStartSample, num = fc.bufferNumSamples;
        if (!gain.isSmoothing())
        {
            // A settled, unity stage is a real bypass: no touch, no denormal work.
            const auto value = gain.getCurrentValue();
            if (juce::approximatelyEqual(value, 1.0f)) return;
            buffer.applyGain(start, num, value);
            return;
        }
        // One shared ramp for every channel: a trim change must not image between L and R.
        for (int i = 0; i < num; ++i)
        {
            const auto value = gain.getNextValue();
            for (int channel = 0; channel < buffer.getNumChannels(); ++channel)
                buffer.getWritePointer(channel)[start + i] *= value;
        }
    }

    void restorePluginStateFromValueTree(const juce::ValueTree& v) override
    {
        tracktion::copyPropertiesToCachedValues(v, trimDb);
        updateTargetGain();
    }

private:
    void updateTargetGain()
    {
        gain.setTargetValue(juce::Decibels::decibelsToGain(static_cast<float>(getTrimDb())));
    }

    juce::CachedValue<float> trimDb { state, stateProperty, getUndoManager(), 0.0f };
    juce::SmoothedValue<float> gain { 1.0f };
};
}
