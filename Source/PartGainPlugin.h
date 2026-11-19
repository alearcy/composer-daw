#pragma once
#include <tracktion_engine/tracktion_engine.h>
#include "GainCurve.h"
#include <atomic>
#include <memory>
#include <vector>

// D77: the playback stage of an audio part's gain curve. It sits in the part's own (clip) plugin list, so playback,
// render and the part's fades and crossfades all hear it; Tracktion's clip level keeps the part gain (D72) and this
// stage plays the rest: the total on the gain line minus the part gain.
//
// The plugin keeps no curve of its own: the session builds the curve as the part plays it (edit seconds) on the
// message thread and hands it over with setCurve. The audio thread reads it through one atomic pointer; a replaced
// curve is kept for two seconds before it is freed (no block lasts that long), so the audio thread never frees,
// allocates or locks. Gain is computed every 16 samples and ramped linearly between them.
namespace composer::partGain
{
inline constexpr const char* xmlTypeName = "composerPartGain";

class PartGainPlugin final : public tracktion::Plugin
{
public:
    explicit PartGainPlugin(tracktion::PluginCreationInfo info) : Plugin(info) {}
    ~PartGainPlugin() override
    {
        notifyListenersOfDeletion();
        delete current.exchange(nullptr);
    }

    static const char* getPluginName() { return "Part Gain"; }
    juce::String getName() const override { return "Part Gain"; }
    juce::String getPluginType() override { return xmlTypeName; }
    juce::String getSelectableDescription() override { return "Part Gain Stage"; }
    bool canBeAddedToClip() override { return true; }
    bool canBeAddedToRack() override { return false; }
    bool canBeAddedToFolderTrack() override { return false; }
    bool canBeMoved() override { return false; }
    bool takesMidiInput() override { return false; }
    bool producesAudioWhenNoAudioInput() override { return false; }
    BusLayout getBusses() const override { return BusLayout::singlePassThrough(); }

    void initialise(const tracktion::PluginInitialisationInfo& info) override { sampleRate = info.sampleRate; last = -1.0f; }
    void deinitialise() override {}
    void reset() override { last = -1.0f; }

    // Message thread. Returns false when the curve is the one already playing.
    bool setCurve(const gainCurve::Played& curve)
    {
        JUCE_ASSERT_MESSAGE_THREAD
        const auto now = juce::Time::getMillisecondCounterHiRes();
        retired.erase(std::remove_if(retired.begin(), retired.end(), [now](const Retired& r) { return now - r.since > 2000.0; }), retired.end());
        if (const auto* playing = current.load(std::memory_order_acquire); playing != nullptr ? *playing == curve : curve.seconds.empty())
            return false;
        auto* next = curve.seconds.empty() ? nullptr : new gainCurve::Played(curve);
        if (auto* old = current.exchange(next, std::memory_order_acq_rel)) retired.push_back({ std::unique_ptr<gainCurve::Played>(old), now });
        return true;
    }
    bool hasCurve() const { return current.load(std::memory_order_acquire) != nullptr; }

    void applyToBuffer(const tracktion::PluginRenderContext& fc) override
    {
        auto* buffer = fc.destBuffer;
        const auto* curve = current.load(std::memory_order_acquire);
        if (buffer == nullptr || fc.bufferNumSamples <= 0 || curve == nullptr) { last = -1.0f; return; }
        const int start = fc.bufferStartSample, num = fc.bufferNumSamples, channels = buffer->getNumChannels();
        const auto t0 = fc.editTime.getStart().inSeconds();
        const auto perSample = fc.editTime.getLength().inSeconds() / num;
        if (last < 0.0f) last = gainCurve::relativeGainAt(*curve, t0, hint);
        constexpr int chunk = 16;
        for (int i = 0; i < num; i += chunk)
        {
            const int n = std::min(chunk, num - i);
            const auto target = gainCurve::relativeGainAt(*curve, t0 + (i + n) * perSample, hint);
            for (int c = 0; c < channels; ++c)
                buffer->applyGainRamp(c, start + i, n, last, target);
            last = target;
        }
    }

private:
    struct Retired { std::unique_ptr<gainCurve::Played> curve; double since = 0; };
    std::atomic<gainCurve::Played*> current { nullptr };
    std::vector<Retired> retired;
    double sampleRate = 48000.0;
    float last = -1.0f;   // the gain at the end of the previous chunk; −1 = start afresh
    size_t hint = 0;
};
}
