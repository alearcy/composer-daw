#pragma once
#include <tracktion_engine/tracktion_engine.h>
#include <array>
#include "RackPerformanceNodes.h"

// D59 native rack nodes: routing utilities that exist only inside a rack (never a plain insert).
//
// Each is a tracktion::Plugin with a stable xmlTypeName, created by the host behaviour's
// createCustomPlugin. A "pin" in the rack editor is a stereo pair of channels; the channel names
// returned here are therefore always in L/R pairs, one pair per pin. Parameters are
// AutomatableParameters so macros (D59.2) can map them. applyToBuffer allocates nothing.
namespace composer::rackNode
{
inline constexpr const char* gainType = "composerRackGain";
inline constexpr const char* msEncodeType = "composerRackMSEncode";
inline constexpr const char* msDecodeType = "composerRackMSDecode";
inline constexpr const char* crossoverType = "composerRackCrossover";
inline constexpr const char* mixType = "composerRackMix";
// D59.5: a template's placeholder: audio and MIDI pass through until a plugin takes its place.
inline constexpr const char* emptyType = "composerRackEmpty";
inline const juce::Identifier captionID { "composerCaption" };
inline constexpr int minimumBands = 2, maximumBands = 5;
// D59.4 modulators (Source/RackModulatorNodes.h): allowed in any rack.
inline constexpr const char* lfoType = "composerRackLfo";
inline constexpr const char* envelopeType = "composerRackEnvelope";
inline constexpr const char* pumpType = "composerRackPump";
inline bool isModulatorType(const juce::String& type) { return type == lfoType || type == envelopeType || type == pumpType; }
// D59.4: a rack's hidden snapshot holder: A and B, and the morph parameter between them.
inline constexpr const char* morphType = "composerRackMorph";

inline bool isNativeType(const juce::String& type)
{
    return type == gainType || type == msEncodeType || type == msDecodeType || type == crossoverType || type == mixType || type == emptyType
        || isMidiType(type) || isModulatorType(type) || type == morphType;
}

inline void addPair(juce::StringArray& names, const juce::String& pin)
{
    names.add(pin + " L");
    names.add(pin + " R");
}

class Node : public tracktion::Plugin
{
public:
    using Plugin::Plugin;
    bool canBeAddedToClip() override { return false; }
    bool canBeAddedToRack() override { return true; }
    bool takesMidiInput() override { return false; }
    bool producesAudioWhenNoAudioInput() override { return false; }
    juce::String getSelectableDescription() override { return getName(); }
    void initialise(const tracktion::PluginInitialisationInfo&) override {}
    void deinitialise() override {}
};

inline juce::String decibels(float value) { return juce::String(value, 1) + " dB"; }
inline juce::String percent(float value) { return juce::String(juce::roundToInt(value * 100.0f)) + " %"; }
inline juce::String hertz(float value)
{
    return value >= 1000.0f ? juce::String(value / 1000.0f, 2) + " kHz" : juce::String(juce::roundToInt(value)) + " Hz";
}

// Gain, balance pan, M/S width and per-side phase invert on one stereo pin.
class GainNode final : public Node
{
public:
    explicit GainNode(tracktion::PluginCreationInfo info) : Node(info)
    {
        auto* um = getUndoManager();
        gainValue.referTo(state, "composerGainDb", um, 0.0f);
        panValue.referTo(state, "composerPan", um, 0.0f);
        widthValue.referTo(state, "composerWidth", um, 1.0f);
        invertLeft.referTo(state, "composerInvertLeft", um, false);
        invertRight.referTo(state, "composerInvertRight", um, false);
        gain = addParam("gain", "Gain", { -60.0f, 24.0f }, decibels, [](const juce::String& s) { return s.getFloatValue(); });
        pan = addParam("pan", "Pan", { -1.0f, 1.0f }, percent, [](const juce::String& s) { return s.getFloatValue() / 100.0f; });
        width = addParam("width", "Width", { 0.0f, 2.0f }, percent, [](const juce::String& s) { return s.getFloatValue() / 100.0f; });
        gain->attachToCurrentValue(gainValue);
        pan->attachToCurrentValue(panValue);
        width->attachToCurrentValue(widthValue);
    }
    ~GainNode() override
    {
        notifyListenersOfDeletion();
        gain->detachFromCurrentValue();
        pan->detachFromCurrentValue();
        width->detachFromCurrentValue();
    }
    static const char* getPluginName() { return "Gain"; }
    juce::String getName() const override { return "Gain"; }
    juce::String getPluginType() override { return gainType; }
    BusLayout getBusses() const override { return BusLayout::singleStereoInOut(); }
    void getChannelNames(juce::StringArray* ins, juce::StringArray* outs) override
    {
        if (ins) addPair(*ins, "In");
        if (outs) addPair(*outs, "Out");
    }
    void initialise(const tracktion::PluginInitialisationInfo& info) override
    {
        for (auto* ramp : { &leftRamp, &rightRamp }) ramp->reset(info.sampleRate, 0.02);
        snap();
    }
    void reset() override { snap(); }
    void applyToBuffer(const tracktion::PluginRenderContext& fc) override
    {
        auto* buffer = fc.destBuffer;
        if (buffer == nullptr || fc.bufferNumSamples <= 0 || buffer->getNumChannels() < 2) return;
        const auto [left, right] = targets();
        leftRamp.setTargetValue(left);
        rightRamp.setTargetValue(right);
        const auto spread = juce::jlimit(0.0f, 2.0f, width->getCurrentValue());
        auto* l = buffer->getWritePointer(0, fc.bufferStartSample);
        auto* r = buffer->getWritePointer(1, fc.bufferStartSample);
        for (int i = 0; i < fc.bufferNumSamples; ++i)
        {
            const auto mid = (l[i] + r[i]) * 0.5f, side = (l[i] - r[i]) * 0.5f * spread;
            l[i] = (mid + side) * leftRamp.getNextValue();
            r[i] = (mid - side) * rightRamp.getNextValue();
        }
    }
    void restorePluginStateFromValueTree(const juce::ValueTree& v) override
    {
        tracktion::copyPropertiesToCachedValues(v, gainValue, panValue, widthValue, invertLeft, invertRight);
    }

    juce::CachedValue<float> gainValue, panValue, widthValue;
    juce::CachedValue<bool> invertLeft, invertRight;
    tracktion::AutomatableParameter::Ptr gain, pan, width;

private:
    std::pair<float, float> targets() const
    {
        const auto level = juce::Decibels::decibelsToGain(gain->getCurrentValue(), -60.0f);
        const auto position = juce::jlimit(-1.0f, 1.0f, pan->getCurrentValue());
        // Balance law: the far side is attenuated linearly, the near side stays at unity.
        const auto left = level * std::min(1.0f, 1.0f - position) * (invertLeft.get() ? -1.0f : 1.0f);
        const auto right = level * std::min(1.0f, 1.0f + position) * (invertRight.get() ? -1.0f : 1.0f);
        return { left, right };
    }
    void snap()
    {
        const auto [left, right] = targets();
        leftRamp.setCurrentAndTargetValue(left);
        rightRamp.setCurrentAndTargetValue(right);
    }
    juce::SmoothedValue<float> leftRamp { 1.0f }, rightRamp { 1.0f };
};

// L/R in, Mid and Side out as two dual-mono pins, so stereo plugins can process each one.
class MSEncodeNode final : public Node
{
public:
    using Node::Node;
    static const char* getPluginName() { return "M/S Encode"; }
    juce::String getName() const override { return "M/S Encode"; }
    juce::String getPluginType() override { return msEncodeType; }
    BusLayout getBusses() const override
    {
        BusLayout layout;
        layout.inputs.push_back(tracktion::ChannelConfiguration::stereo());
        layout.outputs.push_back(tracktion::ChannelConfiguration::stereo());
        layout.outputs.push_back(tracktion::ChannelConfiguration::stereo(2));
        return layout;
    }
    void getChannelNames(juce::StringArray* ins, juce::StringArray* outs) override
    {
        if (ins) addPair(*ins, "In");
        if (outs) { addPair(*outs, "Mid"); addPair(*outs, "Side"); }
    }
    void applyToBuffer(const tracktion::PluginRenderContext& fc) override
    {
        auto* buffer = fc.destBuffer;
        if (buffer == nullptr || fc.bufferNumSamples <= 0 || buffer->getNumChannels() < 4) return;
        float* c[4];
        for (int i = 0; i < 4; ++i) c[i] = buffer->getWritePointer(i, fc.bufferStartSample);
        for (int i = 0; i < fc.bufferNumSamples; ++i)
        {
            const auto l = c[0][i], r = c[1][i];
            const auto mid = (l + r) * 0.5f, side = (l - r) * 0.5f;
            c[0][i] = c[1][i] = mid;
            c[2][i] = c[3][i] = side;
        }
    }
};

// Mid and Side pins in, L/R out: the exact inverse of MSEncodeNode.
class MSDecodeNode final : public Node
{
public:
    using Node::Node;
    static const char* getPluginName() { return "M/S Decode"; }
    juce::String getName() const override { return "M/S Decode"; }
    juce::String getPluginType() override { return msDecodeType; }
    BusLayout getBusses() const override
    {
        BusLayout layout;
        layout.inputs.push_back(tracktion::ChannelConfiguration::stereo());
        layout.inputs.push_back(tracktion::ChannelConfiguration::stereo(2));
        layout.outputs.push_back(tracktion::ChannelConfiguration::stereo());
        return layout;
    }
    void getChannelNames(juce::StringArray* ins, juce::StringArray* outs) override
    {
        if (ins) { addPair(*ins, "Mid"); addPair(*ins, "Side"); }
        if (outs) addPair(*outs, "Out");
    }
    int getNumOutputChannelsGivenInputs(int) override { return 2; }
    void applyToBuffer(const tracktion::PluginRenderContext& fc) override
    {
        auto* buffer = fc.destBuffer;
        if (buffer == nullptr || fc.bufferNumSamples <= 0 || buffer->getNumChannels() < 4) return;
        float* c[4];
        for (int i = 0; i < 4; ++i) c[i] = buffer->getWritePointer(i, fc.bufferStartSample);
        for (int i = 0; i < fc.bufferNumSamples; ++i)
        {
            // A stereo plugin on a dual-mono pin may make it truly stereo: its centre is what counts.
            const auto mid = (c[0][i] + c[1][i]) * 0.5f, side = (c[2][i] + c[3][i]) * 0.5f;
            c[0][i] = mid + side;
            c[1][i] = mid - side;
            c[2][i] = c[3][i] = 0.0f;
        }
    }
};

// 2-5 bands of Linkwitz-Riley 24 dB/oct splits. Every lower band also passes the allpass of each
// higher split, so the band sum equals the input through one allpass chain: flat magnitude.
class CrossoverNode final : public Node
{
public:
    explicit CrossoverNode(tracktion::PluginCreationInfo info) : Node(info)
    {
        auto* um = getUndoManager();
        bandsValue.referTo(state, "composerBands", um, 3);
        static constexpr float defaults[] { 250.0f, 3200.0f, 8000.0f, 14000.0f };
        for (int i = 0; i < maximumBands - 1; ++i)
        {
            const auto id = "split" + juce::String(i + 1);
            splitValues[(size_t) i].referTo(state, "composer" + id, um, defaults[i]);
            splits[(size_t) i] = addParam(id, "Split " + juce::String(i + 1), { 20.0f, 20000.0f, 0.0f, 0.3f }, hertz,
                                          [](const juce::String& s) { return s.getFloatValue(); });
            splits[(size_t) i]->attachToCurrentValue(splitValues[(size_t) i]);
        }
    }
    ~CrossoverNode() override
    {
        notifyListenersOfDeletion();
        for (auto& split : splits) split->detachFromCurrentValue();
    }
    static const char* getPluginName() { return "Crossover"; }
    juce::String getName() const override { return "Crossover"; }
    juce::String getPluginType() override { return crossoverType; }
    int bands() const { return juce::jlimit(minimumBands, maximumBands, bandsValue.get()); }
    BusLayout getBusses() const override
    {
        BusLayout layout;
        layout.inputs.push_back(tracktion::ChannelConfiguration::stereo());
        for (int b = 0; b < bands(); ++b) layout.outputs.push_back(tracktion::ChannelConfiguration::stereo(b * 2));
        return layout;
    }
    static juce::String bandName(int band, int count)
    {
        if (count == 2) return band == 0 ? "Low" : "High";
        if (count == 3) return juce::StringArray { "Low", "Mid", "High" }[band];
        return "Band " + juce::String(band + 1);
    }
    void getChannelNames(juce::StringArray* ins, juce::StringArray* outs) override
    {
        if (ins) addPair(*ins, "In");
        if (outs) for (int b = 0; b < bands(); ++b) addPair(*outs, bandName(b, bands()));
    }
    int getNumOutputChannelsGivenInputs(int) override { return bands() * 2; }
    void initialise(const tracktion::PluginInitialisationInfo& info) override
    {
        const juce::dsp::ProcessSpec spec { info.sampleRate, (juce::uint32) std::max(1, info.blockSizeSamples), 2 };
        sampleRate = info.sampleRate;
        for (auto& split : splitFilters) split.prepare(spec);
        for (auto& row : allpass)
            for (auto& filter : row) { filter.setType(juce::dsp::LinkwitzRileyFilterType::allpass); filter.prepare(spec); }
        updateFrequencies();
    }
    void reset() override
    {
        for (auto& split : splitFilters) split.reset();
        for (auto& row : allpass) for (auto& filter : row) filter.reset();
    }
    void applyToBuffer(const tracktion::PluginRenderContext& fc) override
    {
        auto* buffer = fc.destBuffer;
        const int count = bands();
        if (buffer == nullptr || fc.bufferNumSamples <= 0 || buffer->getNumChannels() < count * 2) return;
        updateFrequencies();
        float* out[maximumBands * 2];
        for (int i = 0; i < count * 2; ++i) out[i] = buffer->getWritePointer(i, fc.bufferStartSample);
        auto write = scopeWrite.load(std::memory_order_relaxed);
        for (int i = 0; i < fc.bufferNumSamples; ++i)
        {
            const float input[2] { out[0][i], out[1][i] };
            scope[(size_t) write].store((input[0] + input[1]) * 0.5f, std::memory_order_relaxed);
            write = (write + 1) & (scopeSize - 1);
            for (int channel = 0; channel < 2; ++channel)
            {
                float band[maximumBands] {};
                auto rest = input[channel];
                for (int k = 0; k < count - 1; ++k)
                {
                    float low = 0, high = 0;
                    splitFilters[(size_t) k].processSample(channel, rest, low, high);
                    band[k] = low;
                    rest = high;
                }
                band[count - 1] = rest;
                for (int k = 0; k < count - 2; ++k)
                    for (int j = k + 1; j < count - 1; ++j)
                        band[k] = allpass[(size_t) k][(size_t) j].processSample(channel, band[k]);
                for (int b = 0; b < count; ++b) out[b * 2 + channel][i] = band[b];
            }
        }
        scopeWrite.store(write, std::memory_order_release);
    }
    // The input the editor's live spectrum reads: the newest `count` mono samples, oldest first.
    // Lock-free; a torn block only costs one frame of display accuracy.
    static constexpr int scopeSize = 4096;
    void copyScope(float* dest, int count) const
    {
        count = std::min(count, scopeSize);
        const auto end = scopeWrite.load(std::memory_order_acquire);
        for (int i = 0; i < count; ++i)
            dest[i] = scope[(size_t) ((end - count + i) & (scopeSize - 1))].load(std::memory_order_relaxed);
    }
    void restorePluginStateFromValueTree(const juce::ValueTree& v) override
    {
        tracktion::copyPropertiesToCachedValues(v, bandsValue);
        for (auto& split : splitValues) tracktion::copyPropertiesToCachedValues(v, split);
    }

    juce::CachedValue<int> bandsValue;
    std::array<juce::CachedValue<float>, maximumBands - 1> splitValues;
    std::array<tracktion::AutomatableParameter::Ptr, maximumBands - 1> splits;

private:
    void updateFrequencies()
    {
        if (sampleRate <= 0) return;
        const auto nyquistGuard = static_cast<float>(sampleRate * 0.45);
        float previous = 10.0f;
        for (int k = 0; k < maximumBands - 1; ++k)
        {
            // Splits stay ordered and apart, whatever automation does to any single one.
            const auto frequency = juce::jlimit(previous * 1.05f, nyquistGuard, splits[(size_t) k]->getCurrentValue());
            previous = frequency;
            if (juce::approximatelyEqual(frequency, current[(size_t) k])) continue;
            current[(size_t) k] = frequency;
            splitFilters[(size_t) k].setCutoffFrequency(frequency);
            for (int row = 0; row < k; ++row) allpass[(size_t) row][(size_t) k].setCutoffFrequency(frequency);
        }
    }
    double sampleRate = 0;
    std::array<std::atomic<float>, scopeSize> scope {};
    std::atomic<int> scopeWrite { 0 };
    std::array<float, maximumBands - 1> current {};
    std::array<juce::dsp::LinkwitzRileyFilter<float>, maximumBands - 1> splitFilters;
    std::array<std::array<juce::dsp::LinkwitzRileyFilter<float>, maximumBands - 1>, maximumBands - 1> allpass;
};

// Dry and Wet pins in, one Wet amount with an equal-power law, L/R out: parallel FX in one node.
class MixNode final : public Node
{
public:
    explicit MixNode(tracktion::PluginCreationInfo info) : Node(info)
    {
        wetValue.referTo(state, "composerWet", getUndoManager(), 0.5f);
        wet = addParam("wet", "Wet", { 0.0f, 1.0f }, percent, [](const juce::String& s) { return s.getFloatValue() / 100.0f; });
        wet->attachToCurrentValue(wetValue);
    }
    ~MixNode() override
    {
        notifyListenersOfDeletion();
        wet->detachFromCurrentValue();
    }
    static const char* getPluginName() { return "Mix"; }
    juce::String getName() const override { return "Mix"; }
    juce::String getPluginType() override { return mixType; }
    BusLayout getBusses() const override
    {
        BusLayout layout;
        layout.inputs.push_back(tracktion::ChannelConfiguration::stereo());
        layout.inputs.push_back(tracktion::ChannelConfiguration::stereo(2));
        layout.outputs.push_back(tracktion::ChannelConfiguration::stereo());
        return layout;
    }
    void getChannelNames(juce::StringArray* ins, juce::StringArray* outs) override
    {
        if (ins) { addPair(*ins, "Dry"); addPair(*ins, "Wet"); }
        if (outs) addPair(*outs, "Out");
    }
    int getNumOutputChannelsGivenInputs(int) override { return 2; }
    static std::pair<float, float> law(float amount)
    {
        const auto angle = juce::jlimit(0.0f, 1.0f, amount) * juce::MathConstants<float>::halfPi;
        return { std::cos(angle), std::sin(angle) };
    }
    void initialise(const tracktion::PluginInitialisationInfo& info) override
    {
        ramp.reset(info.sampleRate, 0.02);
        ramp.setCurrentAndTargetValue(wet->getCurrentValue());
    }
    void reset() override { ramp.setCurrentAndTargetValue(wet->getCurrentValue()); }
    void applyToBuffer(const tracktion::PluginRenderContext& fc) override
    {
        auto* buffer = fc.destBuffer;
        if (buffer == nullptr || fc.bufferNumSamples <= 0 || buffer->getNumChannels() < 4) return;
        ramp.setTargetValue(wet->getCurrentValue());
        float* c[4];
        for (int i = 0; i < 4; ++i) c[i] = buffer->getWritePointer(i, fc.bufferStartSample);
        for (int i = 0; i < fc.bufferNumSamples; ++i)
        {
            const auto [dryGain, wetGain] = law(ramp.getNextValue());
            c[0][i] = c[0][i] * dryGain + c[2][i] * wetGain;
            c[1][i] = c[1][i] * dryGain + c[3][i] * wetGain;
            c[2][i] = c[3][i] = 0.0f;
        }
    }
    void restorePluginStateFromValueTree(const juce::ValueTree& v) override { tracktion::copyPropertiesToCachedValues(v, wetValue); }

    juce::CachedValue<float> wetValue;
    tracktion::AutomatableParameter::Ptr wet;

private:
    juce::SmoothedValue<float> ramp { 0.5f };
};

// D59.5: passes its stereo pin and its MIDI untouched; its caption names the template branch ("Low", "Side").
class EmptyNode final : public Node
{
public:
    using Node::Node;
    ~EmptyNode() override { notifyListenersOfDeletion(); }
    static const char* getPluginName() { return "Empty"; }
    juce::String getName() const override { return "Empty"; }
    juce::String getPluginType() override { return emptyType; }
    bool takesMidiInput() override { return true; }
    BusLayout getBusses() const override { return BusLayout::singleStereoInOut(); }
    void getChannelNames(juce::StringArray* ins, juce::StringArray* outs) override
    {
        if (ins) addPair(*ins, "In");
        if (outs) addPair(*outs, "Out");
    }
    void applyToBuffer(const tracktion::PluginRenderContext&) override {}
};

inline tracktion::Plugin::Ptr create(const juce::String& type, tracktion::PluginCreationInfo info)
{
    if (type == gainType) return new GainNode(std::move(info));
    if (type == msEncodeType) return new MSEncodeNode(std::move(info));
    if (type == msDecodeType) return new MSDecodeNode(std::move(info));
    if (type == crossoverType) return new CrossoverNode(std::move(info));
    if (type == mixType) return new MixNode(std::move(info));
    if (type == emptyType) return new EmptyNode(std::move(info));
    return createMidi(type, std::move(info));
}
}
