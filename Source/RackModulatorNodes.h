#pragma once
#include "RackNodes.h"
#include "Modulation.h"
#include <map>

// D59.4 modulators: LFO, Envelope and Pump. Each is a rack node (allowed in any rack) and a
// modulation source (Source/Modulation.h): its value, published every block, moves the controls its
// mod cables reach. The LFO is bipolar (-1..1), Envelope and Pump unipolar (0..1); depth scales it.
// They run with the transport stopped or playing; synced ones follow the project grid while playing
// and a clock at the project tempo while stopped, as the Arpeggiator does.
namespace composer::rackNode
{
inline juce::String milliseconds(float v) { return v < 10.0f ? juce::String(v, 1) + " ms" : juce::String(juce::roundToInt(v)) + " ms"; }
inline float parseNumber(const juce::String& s) { return s.retainCharacters("0123456789.-").getFloatValue(); }

// The project grid at a block's start: beats from the timeline while playing, from a free clock at
// the project tempo while stopped. Positions are adopted on the message thread.
class GridClock
{
public:
    struct Now { double beat = 0.0, bpm = 120.0, barBeats = 4.0; bool started = false, jumped = false; };
    void adopt(tracktion::Edit& edit)
    {
        auto next = std::make_unique<tracktion::tempo::Sequence::Position>(tracktion::createPosition(edit.tempoSequence));
        const juce::SpinLock::ScopedLockType lock(tempoLock);
        tempo = std::move(next);
    }
    void restart() { running = wasPlaying = false; freeBeat = expected = 0.0; }
    Now advance(const tracktion::PluginRenderContext& fc, double sampleRate)
    {
        // A failed try-lock (adopt on the message thread) keeps the last tempo and the free clock's beat.
        Now now { freeBeat, lastBpm, lastBarBeats };
        {
            const juce::SpinLock::ScopedTryLockType lock(tempoLock);
            if (lock.isLocked() && tempo != nullptr)
            {
                tempo->set(fc.editTime.getStart());
                now.bpm = tempo->getTempo();
                const auto signature = tempo->getTimeSignature();
                now.barBeats = 4.0 * signature.numerator / std::max(1, signature.denominator);
                if (fc.isPlaying || wasPlaying || !running) now.beat = tempo->getBeats().inBeats();
                lastBpm = now.bpm;
                lastBarBeats = now.barBeats;
            }
        }
        now.started = fc.isPlaying && !wasPlaying;
        now.jumped = !running || std::abs(now.beat - expected) > 1.0e-3;
        running = true;
        wasPlaying = fc.isPlaying;
        expected = freeBeat = now.beat + now.bpm / 60.0 / sampleRate * fc.bufferNumSamples;
        return now;
    }

private:
    juce::SpinLock tempoLock;
    std::unique_ptr<tracktion::tempo::Sequence::Position> tempo;
    double freeBeat = 0.0, expected = 0.0, lastBpm = 120.0, lastBarBeats = 4.0;
    bool wasPlaying = false, running = false;
};

class ModulatorNode : public MidiNode, public modulation::Output
{
public:
    using MidiNode::MidiNode;
    tracktion::EditItemID modulatorID() const override { return itemID; }
    float modulationValue() const noexcept override { return output.load(std::memory_order_relaxed); }
    bool modulationOn() const noexcept override { return enabled.get(); }
    void initialise(const tracktion::PluginInitialisationInfo& info) override
    {
        MidiNode::initialise(info);
        sampleRate = info.sampleRate;
        clock.adopt(edit);
        clock.restart();
    }
    void initialiseWithoutStopping(const tracktion::PluginInitialisationInfo&) override { clock.adopt(edit); }

protected:
    void publish(float v) { output.store(v, std::memory_order_relaxed); }
    std::atomic<float> output { 0.0f };
    double sampleRate = 44100.0;
    GridClock clock;
};

//==============================================================================
// LFO: a shape repeated every cycle, synced (1/64 to 8 bars, triplet, dotted) or free in Hz.
class LfoNode final : public ModulatorNode
{
public:
    enum Shape { sine = 0, triangle, sawUp, sawDown, square, sampleHold, smoothRandom, custom };
    enum Retrigger { free = 0, onPlay, onNote };
    static juce::StringArray shapeNames() { return { "Sine", "Triangle", "Saw up", "Saw down", "Square", "S&H", "Smooth", "Custom" }; }
    static juce::StringArray rateNames() { return { "1/64", "1/32", "1/16", "1/8", "1/4", "1/2", "1 bar", "2 bars", "4 bars", "8 bars" }; }
    static juce::StringArray feelNames() { return { "Straight", "Triplet", "Dotted" }; }
    static juce::StringArray retriggerNames() { return { "Free", "On play", "On note" }; }
    static juce::StringArray snapNames() { return { "Off", "1/8", "1/16", "1/32" }; }
    static constexpr int maximumPoints = 32;
    struct Point { float x = 0.0f, y = 0.0f, bend = 0.0f; }; // y -1..1; bend of the segment after it, -1..1
    static juce::String defaultPoints() { return "0:-1:0;0.5:1:0;1:-1:0"; }

    explicit LfoNode(tracktion::PluginCreationInfo info) : ModulatorNode(info)
    {
        depth.bind(*this, addParam("depth", "Depth", { 0.0f, 1.0f }, percent, [](const juce::String& s) { return parseNumber(s) / 100.0f; }), "Depth", 1.0f);
        hertz.bind(*this, addParam("rate", "Rate", { 0.01f, 40.0f, 0.0f, 0.3f },
            [](float v) { return juce::String(v, v < 10.0f ? 2 : 1) + " Hz"; }, parseNumber), "RateHz", 1.0f);
        phase.bind(*this, addParam("phase", "Phase", { 0.0f, 360.0f, 1.0f },
            [](float v) { return juce::String(juce::roundToInt(v)) + juce::String::fromUTF8("°"); }, parseNumber), "Phase", 0.0f);
        declare("shape", 0, custom, sine);
        declare("sync", 0, 1, 1);
        declare("rateIndex", 0, rateNames().size() - 1, 5);
        declare("feel", 0, 2, 0);
        declare("retrigger", 0, onNote, free);
        declare("snap", 0, 3, 1);
        declared = true;
        mirrored();
    }
    ~LfoNode() override
    {
        notifyListenersOfDeletion();
        for (auto* bound : { &depth, &hertz, &phase }) bound->release();
    }
    static const char* getPluginName() { return "LFO"; }
    juce::String getName() const override { return "LFO"; }
    juce::String getPluginType() override { return lfoType; }
    bool modulationBipolar() const noexcept override { return true; }

    std::optional<juce::String> text(const juce::String& key) const override
    {
        if (key != "points") return std::nullopt;
        return state.getProperty("composerPoints", defaultPoints()).toString();
    }
    juce::Result setText(const juce::String& key, const juce::String& value, juce::UndoManager* undo) override
    {
        if (key != "points") return juce::Result::fail("Unknown node setting.");
        const auto parsed = parsePoints(value);
        if (parsed.empty()) return juce::Result::fail("A custom shape needs 2 to 32 points from 0 to 1.");
        state.setProperty("composerPoints", formatPoints(parsed), undo);
        return juce::Result::ok();
    }
    std::vector<Point> points() const { return parsePoints(*text("points")); }

    // Points "x:y:bend;..." sorted, first at x 0 and last at x 1. Empty when invalid.
    static std::vector<Point> parsePoints(const juce::String& raw)
    {
        std::vector<Point> result;
        for (const auto& token : juce::StringArray::fromTokens(raw, ";", {}))
        {
            const auto parts = juce::StringArray::fromTokens(token, ":", {});
            if (parts.size() < 2) return {};
            Point p { parts[0].getFloatValue(), parts[1].getFloatValue(), parts.size() > 2 ? parts[2].getFloatValue() : 0.0f };
            if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.bend)) return {};
            result.push_back({ juce::jlimit(0.0f, 1.0f, p.x), juce::jlimit(-1.0f, 1.0f, p.y), juce::jlimit(-1.0f, 1.0f, p.bend) });
        }
        std::stable_sort(result.begin(), result.end(), [](auto& a, auto& b) { return a.x < b.x; });
        if (result.size() < 2 || result.size() > (size_t) maximumPoints) return {};
        result.front().x = 0.0f;
        result.back().x = 1.0f;
        return result;
    }
    static juce::String formatPoints(const std::vector<Point>& points)
    {
        juce::StringArray tokens;
        for (const auto& p : points)
            tokens.add(juce::String(p.x, 4) + ":" + juce::String(p.y, 4) + ":" + juce::String(p.bend, 3));
        return tokens.joinIntoString(";");
    }
    // A bent segment: positive bend eases in, negative eases out.
    static float bent(float t, float bend)
    {
        const auto power = 1.0f + 3.0f * std::abs(bend);
        return bend >= 0.0f ? std::pow(t, power) : 1.0f - std::pow(1.0f - t, power);
    }
    static float customAt(const Point* p, int count, float x)
    {
        for (int i = 0; i + 1 < count; ++i)
            if (x <= p[i + 1].x)
            {
                const auto span = p[i + 1].x - p[i].x;
                const auto t = span > 0.0f ? (x - p[i].x) / span : 1.0f;
                return p[i].y + (p[i + 1].y - p[i].y) * bent(t, p[i].bend);
            }
        return count > 0 ? p[count - 1].y : 0.0f;
    }
    static float randomFor(std::int64_t cycle)
    {
        auto h = static_cast<std::uint64_t>(cycle) * 0x9E3779B97F4A7C15ull + 0x59a4ull;
        h ^= h >> 31; h *= 0xBF58476D1CE4E5B9ull; h ^= h >> 29;
        return static_cast<float>((h >> 11) & 0xFFFFFF) / static_cast<float>(0xFFFFFF) * 2.0f - 1.0f;
    }
    // The shape at a phase 0..1 of cycle `cycle` (random shapes draw one value per cycle); shared by
    // the node and the editor's shape display.
    static float shapeAt(int shape, float x, std::int64_t cycle, const Point* custom, int customCount)
    {
        switch (shape)
        {
            case sine: return std::sin(x * juce::MathConstants<float>::twoPi);
            case triangle: return x < 0.25f ? x * 4.0f : x < 0.75f ? 2.0f - x * 4.0f : x * 4.0f - 4.0f;
            case sawUp: return x * 2.0f - 1.0f;
            case sawDown: return 1.0f - x * 2.0f;
            case square: return x < 0.5f ? 1.0f : -1.0f;
            case sampleHold: return randomFor(cycle);
            case smoothRandom:
            {
                const auto t = 0.5f - 0.5f * std::cos(x * juce::MathConstants<float>::pi);
                return randomFor(cycle) + (randomFor(cycle + 1) - randomFor(cycle)) * t;
            }
            default: return customAt(custom, customCount, x);
        }
    }
    float wave(int shape, double at, std::int64_t cycle) const
    {
        return shapeAt(shape, static_cast<float>(at), cycle, livePoints.data(), livePointCount);
    }
    double cycleBeats(double barBeats) const
    {
        static constexpr double notes[] { 1.0 / 16.0, 1.0 / 8.0, 0.25, 0.5, 1.0, 2.0 };
        const int index = read(2);
        auto beats = index < 6 ? notes[index] : barBeats * (index == 6 ? 1 : index == 7 ? 2 : index == 8 ? 4 : 8);
        const int feel = read(3);
        return feel == 1 ? beats * 2.0 / 3.0 : feel == 2 ? beats * 1.5 : beats;
    }
    // The phase the UI shows a dot at, 0..1.
    float displayPhase() const { return shownPhase.load(std::memory_order_relaxed); }

    void applyToBuffer(const tracktion::PluginRenderContext& fc) override
    {
        takePoints();
        const auto now = clock.advance(fc, sampleRate);
        bool noteRestart = false;
        if (auto* midi = fc.bufferForMidiMessages)
        {
            for (const auto& m : *midi) noteRestart = noteRestart || m.isNoteOn();
            midi->clear();
        }
        const int mode = read(4);
        const bool synced = read(1) != 0;
        const double length = cycleBeats(now.barBeats);
        const double seconds = fc.bufferNumSamples / sampleRate;
        const double cycles = synced ? now.bpm / 60.0 / std::max(1.0e-6, length) * seconds : hertz.get() * seconds;
        const double offset = phase.get() / 360.0;
        double at = 0.0;
        if (synced && mode == free && (fc.isPlaying || now.jumped))
            accumulated = now.beat / std::max(1.0e-6, length); // locked to the bar grid
        else
        {
            if ((mode == onPlay && now.started) || (mode == onNote && noteRestart)) accumulated = 0.0;
            accumulated += cycles;
        }
        at = accumulated + offset;
        const auto cycle = static_cast<std::int64_t>(std::floor(at));
        const auto within = at - std::floor(at);
        shownPhase.store(static_cast<float>(within), std::memory_order_relaxed);
        publish(juce::jlimit(-1.0f, 1.0f, wave(read(0), within, cycle) * depth.get()));
    }

    Bound depth, hertz, phase;

protected:
    void mirrored() override
    {
        if (!declared) return;
        auto parsed = points();
        const juce::SpinLock::ScopedLockType lock(pointsLock);
        pendingCount = static_cast<int>(parsed.size());
        std::copy(parsed.begin(), parsed.end(), pending.begin());
        pointsChanged = true;
    }

private:
    void takePoints()
    {
        const juce::SpinLock::ScopedTryLockType lock(pointsLock);
        if (!lock.isLocked() || !pointsChanged) return;
        livePoints = pending;
        livePointCount = pendingCount;
        pointsChanged = false;
    }
    bool declared = false;
    juce::SpinLock pointsLock;
    std::array<Point, maximumPoints> pending {}, livePoints {};
    int pendingCount = 0, livePointCount = 0;
    bool pointsChanged = false;
    double accumulated = 0.0;
    std::atomic<float> shownPhase { 0.0f };
};

//==============================================================================
// Envelope: Follow tracks its audio input's level; AD to AHDSR fire a shaped envelope on an audio
// threshold crossing or on MIDI note-ons, and release on falling back under or on the last note-off.
class EnvelopeNode final : public ModulatorNode
{
public:
    enum Mode { follow = 0, ad, ads, adsr, ahdsr };
    enum Trigger { audio = 0, midiNotes };
    static juce::StringArray modeNames() { return { "Follow", "AD", "ADS", "ADSR", "AHDSR" }; }
    static juce::StringArray triggerNames() { return { "Audio", "MIDI" }; }
    static constexpr float hysteresisDb = 3.0f;

    explicit EnvelopeNode(tracktion::PluginCreationInfo info) : ModulatorNode(info)
    {
        const auto time = [this](const char* id, const char* name, float high, float fallback, Bound& bound)
        { bound.bind(*this, addParam(id, name, { 0.0f, high, 0.0f, 0.35f }, milliseconds, parseNumber), name, fallback); };
        time("attack", "Attack", 5000.0f, 12.0f, attack);
        time("hold", "Hold", 5000.0f, 0.0f, hold);
        time("decay", "Decay", 5000.0f, 240.0f, decay);
        sustain.bind(*this, addParam("sustain", "Sustain", { 0.0f, 1.0f }, percent, [](const juce::String& s) { return parseNumber(s) / 100.0f; }), "Sustain", 0.6f);
        time("release", "Release", 10000.0f, 400.0f, release);
        depth.bind(*this, addParam("depth", "Depth", { 0.0f, 1.0f }, percent, [](const juce::String& s) { return parseNumber(s) / 100.0f; }), "Depth", 0.8f);
        threshold.bind(*this, addParam("threshold", "Threshold", { -60.0f, 0.0f }, decibels, parseNumber), "Threshold", -24.0f);
        declare("mode", 0, ahdsr, adsr);
        declare("trigger", 0, midiNotes, audio);
        declare("retrigger", 0, 1, 1);
    }
    ~EnvelopeNode() override
    {
        notifyListenersOfDeletion();
        for (auto* bound : { &attack, &hold, &decay, &sustain, &release, &depth, &threshold }) bound->release();
    }
    static const char* getPluginName() { return "Envelope"; }
    juce::String getName() const override { return "Envelope"; }
    juce::String getPluginType() override { return envelopeType; }
    bool modulationBipolar() const noexcept override { return false; }
    bool takesAudioInput() override { return true; }
    BusLayout getBusses() const override { return BusLayout::singleStereoInOut(); }
    int getNumOutputChannelsGivenInputs(int) override { return 2; }
    void getChannelNames(juce::StringArray* ins, juce::StringArray*) override { if (ins) addPair(*ins, "Audio"); }
    void reset() override { MidiNode::reset(); stage = idle; level = 0.0f; follower = 0.0f; notesHeld = 0; }

    void applyToBuffer(const tracktion::PluginRenderContext& fc) override
    {
        const int samples = fc.bufferNumSamples;
        const int mode = read(0), trigger = read(1);
        const bool retrigger = read(2) != 0;
        // MIDI gates, at the block's start: note-on attacks, the last note-off releases.
        if (auto* midi = fc.bufferForMidiMessages)
        {
            if (mode != follow && trigger == midiNotes)
                for (const auto& m : *midi)
                {
                    if (m.isNoteOn()) { ++notesHeld; gateOn(retrigger); }
                    else if (m.isNoteOff() && notesHeld > 0 && --notesHeld == 0) gateOff(mode);
                }
            if (midi->isAllNotesOff && notesHeld > 0) { notesHeld = 0; gateOff(mode); }
            midi->clear();
        }
        const auto* buffer = fc.destBuffer;
        const int channels = buffer != nullptr ? std::min(2, buffer->getNumChannels()) : 0;
        const auto rise = coefficient(mode == follow ? attack.get() : 1.0f), fall = coefficient(mode == follow ? release.get() : 50.0f);
        const auto gate = juce::Decibels::decibelsToGain(threshold.get()), regate = juce::Decibels::decibelsToGain(threshold.get() - hysteresisDb);
        for (int i = 0; i < samples; ++i)
        {
            float peak = 0.0f;
            for (int c = 0; c < channels; ++c) peak = std::max(peak, std::abs(buffer->getSample(c, fc.bufferStartSample + i)));
            follower = peak > follower ? peak + (follower - peak) * rise : peak + (follower - peak) * fall;
            if (mode != follow && trigger == audio)
            {
                if (!above && follower >= gate) { above = true; gateOn(retrigger); }
                else if (above && follower < regate) { above = false; gateOff(mode); }
            }
            if (mode != follow) step(mode);
        }
        if (buffer != nullptr) fc.destBuffer->clear(fc.bufferStartSample, samples);
        const auto value = mode == follow
            ? juce::jmap(juce::jlimit(-60.0f, 0.0f, juce::Decibels::gainToDecibels(follower, -60.0f)), -60.0f, 0.0f, 0.0f, 1.0f)
            : level;
        publish(juce::jlimit(0.0f, 1.0f, value * depth.get()));
    }
    // The stage the UI may show: 0 idle, 1 attack, 2 hold, 3 decay, 4 sustain, 5 release.
    int displayStage() const { return shownStage.load(std::memory_order_relaxed); }

    Bound attack, hold, decay, sustain, release, depth, threshold;

private:
    enum Stage { idle = 0, attacking, holding, decaying, sustaining, releasing };
    float coefficient(float ms) const
    {
        const auto samples = std::max(1.0, ms * 0.001 * sampleRate);
        return static_cast<float>(std::exp(-1.0 / samples));
    }
    float perSample(float ms) const { return static_cast<float>(1.0 / std::max(1.0, ms * 0.001 * sampleRate)); }
    void gateOn(bool retrigger)
    {
        if (!retrigger && stage != idle && stage != releasing) return;
        stage = attacking;
        held = 0.0;
    }
    void gateOff(int mode)
    {
        // AD has no sustain: it runs its course; ADS falls over its decay time, the others over release.
        if (mode == ad || stage == idle) return;
        stage = releasing;
        releaseFrom = std::max(level, 1.0e-6f);
        fallTime = mode == ads ? decay.get() : release.get();
    }
    void step(int mode)
    {
        switch (stage)
        {
            case attacking:
                level += perSample(attack.get());
                if (level >= 1.0f) { level = 1.0f; stage = mode == ahdsr ? holding : decaying; held = 0.0; }
                break;
            case holding:
                held += 1.0 / sampleRate;
                if (held * 1000.0 >= hold.get()) stage = decaying;
                break;
            case decaying:
            {
                const auto floor = mode == ad ? 0.0f : sustain.get();
                level -= (1.0f - floor) * perSample(decay.get());
                if (level <= floor) { level = floor; stage = mode == ad ? idle : sustaining; }
                break;
            }
            case sustaining: level = sustain.get(); break;
            case releasing:
                level -= releaseFrom * perSample(fallTime);
                if (level <= 0.0f) { level = 0.0f; stage = idle; }
                break;
            case idle: default: level = 0.0f; break;
        }
        shownStage.store(stage, std::memory_order_relaxed);
    }
    Stage stage = idle;
    float level = 0.0f, follower = 0.0f, releaseFrom = 1.0f, fallTime = 400.0f;
    double held = 0.0;
    bool above = false;
    int notesHeld = 0;
    std::atomic<int> shownStage { 0 };
};

//==============================================================================
// Pump: rhythmic ducking. Grid ducks on the project grid with no input; Sidechain on a hit at its
// sidechain pin; MIDI note on note-ons at its MIDI pin. Lookahead delays the audio (reported latency)
// so a hit's duck starts early. The mod output carries the duck (0 none, 1 full depth).
class PumpNode final : public ModulatorNode
{
public:
    enum Trigger { grid = 0, sidechainHit, midiNote };
    static juce::StringArray triggerNames() { return { "Grid", "Sidechain", "MIDI note" }; }
    static juce::StringArray rateNames() { return { "1/1", "1/2", "1/4", "1/8", "1/16" }; }
    static constexpr int maximumLookaheadTenths = 100; // 10.0 ms
    // shortcut: a fixed hit detector (rise over -24 dBFS, re-armed under -36 dBFS); add a threshold if users ask.
    static constexpr float hitDb = -24.0f, rearmDb = -36.0f;

    explicit PumpNode(tracktion::PluginCreationInfo info) : ModulatorNode(info)
    {
        depth.bind(*this, addParam("depth", "Depth", { -48.0f, 0.0f }, decibels, parseNumber), "DepthDb", -12.0f);
        attack.bind(*this, addParam("attack", "Attack", { 0.0f, 100.0f, 0.0f, 0.5f }, milliseconds, parseNumber), "Attack", 2.0f);
        release.bind(*this, addParam("release", "Release", { 10.0f, 2000.0f, 0.0f, 0.4f }, milliseconds, parseNumber), "Release", 180.0f);
        curve.bind(*this, addParam("curve", "Curve", { -1.0f, 1.0f }, percent, [](const juce::String& s) { return parseNumber(s) / 100.0f; }), "Curve", -0.3f);
        declare("trigger", 0, midiNote, grid);
        declare("rate", 0, rateNames().size() - 1, 2);
        declare("note", -1, 127, -1);
        declare("lookahead", 0, maximumLookaheadTenths, 0);
    }
    ~PumpNode() override
    {
        notifyListenersOfDeletion();
        for (auto* bound : { &depth, &attack, &release, &curve }) bound->release();
    }
    static const char* getPluginName() { return "Pump"; }
    juce::String getName() const override { return "Pump"; }
    juce::String getPluginType() override { return pumpType; }
    bool modulationBipolar() const noexcept override { return false; }
    bool takesAudioInput() override { return true; }
    BusLayout getBusses() const override
    {
        BusLayout layout;
        layout.inputs.push_back(tracktion::ChannelConfiguration::stereo());
        layout.inputs.push_back(tracktion::ChannelConfiguration::stereo(2));
        layout.outputs.push_back(tracktion::ChannelConfiguration::stereo());
        return layout;
    }
    int getNumOutputChannelsGivenInputs(int) override { return 2; }
    void getChannelNames(juce::StringArray* ins, juce::StringArray* outs) override
    {
        if (ins) { addPair(*ins, "Audio"); addPair(*ins, "Sidechain"); }
        if (outs) addPair(*outs, "Out");
    }
    double getLatencySeconds() override { return read(3) / 10000.0; }
    void initialise(const tracktion::PluginInitialisationInfo& info) override
    {
        ModulatorNode::initialise(info);
        delay.setSize(2, static_cast<int>(std::ceil(info.sampleRate * maximumLookaheadTenths / 10000.0)) + 2);
        reset();
    }
    void reset() override
    {
        MidiNode::reset();
        delay.clear();
        writeAt = 0;
        duck = 0.0f; phase = Phase::idle; armed = true;
    }

    // The duck at a time `t` 0..1 into its attack or release (UI and DSP).
    static float shaped(float t, float bend)
    {
        t = juce::jlimit(0.0f, 1.0f, t);
        const auto power = 1.0f + 3.0f * std::abs(bend);
        return bend >= 0.0f ? std::pow(t, power) : 1.0f - std::pow(1.0f - t, power);
    }

    void applyToBuffer(const tracktion::PluginRenderContext& fc) override
    {
        const int samples = fc.bufferNumSamples;
        const auto now = clock.advance(fc, sampleRate);
        const int trigger = read(0), note = read(2);
        const int lookahead = std::min(delay.getNumSamples() - 1, static_cast<int>(std::round(read(3) / 10000.0 * sampleRate)));
        std::array<int, 64> hits {};
        int hitCount = 0;
        if (auto* midi = fc.bufferForMidiMessages)
        {
            if (trigger == midiNote)
                for (const auto& m : *midi)
                    if (m.isNoteOn() && (note < 0 || m.getNoteNumber() == note) && hitCount < (int) hits.size())
                        hits[(size_t) hitCount++] = juce::jlimit(0, samples - 1, static_cast<int>(m.getTimeStamp() - fc.midiBufferOffset));
            midi->clear();
        }
        static constexpr double rates[] { 4.0, 2.0, 1.0, 0.5, 0.25 };
        const double every = rates[juce::jlimit(0, 4, read(1))];
        const double beatsPerSample = now.bpm / 60.0 / sampleRate;
        // The grid is read where the delayed audio is, so the duck lines up with what is heard.
        double beat = now.beat - lookahead * beatsPerSample;
        auto* buffer = fc.destBuffer;
        const int channels = buffer != nullptr ? buffer->getNumChannels() : 0;
        const auto hitGain = juce::Decibels::decibelsToGain(hitDb), rearmGain = juce::Decibels::decibelsToGain(rearmDb);
        const auto attackSamples = std::max(1.0, attack.get() * 0.001 * sampleRate);
        const auto releaseSamples = std::max(1.0, release.get() * 0.001 * sampleRate);
        const auto bend = curve.get(), floorDb = depth.get();
        int nextHit = 0;
        for (int i = 0; i < samples; ++i, beat += beatsPerSample)
        {
            bool fire = false;
            if (trigger == grid)
            {
                const auto previous = std::floor((beat - beatsPerSample) / every), here = std::floor(beat / every);
                fire = here != previous || (i == 0 && now.jumped && std::abs(beat / every - here) < 1.0e-9);
            }
            else if (trigger == midiNote)
                while (nextHit < hitCount && hits[(size_t) nextHit] <= i) { fire = true; ++nextHit; }
            else if (channels >= 4)
            {
                const auto level = std::max(std::abs(buffer->getSample(2, fc.bufferStartSample + i)), std::abs(buffer->getSample(3, fc.bufferStartSample + i)));
                if (armed && level >= hitGain) { fire = true; armed = false; }
                else if (!armed && level < rearmGain) armed = true;
            }
            if (fire) { phase = Phase::attacking; from = duck; elapsed = 0.0; }
            if (phase == Phase::attacking)
            {
                elapsed += 1.0;
                duck = from + (1.0f - from) * static_cast<float>(std::min(1.0, elapsed / attackSamples));
                if (elapsed >= attackSamples) { phase = Phase::releasing; elapsed = 0.0; }
            }
            else if (phase == Phase::releasing)
            {
                elapsed += 1.0;
                duck = 1.0f - shaped(static_cast<float>(elapsed / releaseSamples), bend);
                if (elapsed >= releaseSamples) { phase = Phase::idle; duck = 0.0f; }
            }
            const auto gain = juce::Decibels::decibelsToGain(floorDb * duck);
            for (int c = 0; c < std::min(2, channels); ++c)
            {
                auto* data = buffer->getWritePointer(c, fc.bufferStartSample);
                const auto in = data[i];
                float out = in;
                if (lookahead > 0)
                {
                    delay.setSample(c, writeAt, in);
                    const int readAt = (writeAt - lookahead + delay.getNumSamples()) % delay.getNumSamples();
                    out = delay.getSample(c, readAt);
                }
                data[i] = out * gain;
            }
            if (lookahead > 0) writeAt = (writeAt + 1) % delay.getNumSamples();
        }
        for (int c = 2; c < channels; ++c) buffer->clear(c, fc.bufferStartSample, samples);
        publish(juce::jlimit(0.0f, 1.0f, duck));
    }

    Bound depth, attack, release, curve;

private:
    enum class Phase { idle, attacking, releasing };
    juce::AudioBuffer<float> delay;
    int writeAt = 0;
    float duck = 0.0f, from = 0.0f;
    double elapsed = 0.0;
    Phase phase = Phase::idle;
    bool armed = true;
};

//==============================================================================
// Snapshots A and B of a rack's macros, and the morph between them. Hidden (never drawn as a node);
// created by the first Store. The morph is a parameter, so automation and mod cables reach it.
class MorphNode final : public Node
{
public:
    explicit MorphNode(tracktion::PluginCreationInfo info) : Node(info)
    {
        morphValue.referTo(state, "composerMorph", getUndoManager(), 0.0f);
        morph = addParam("morph", "Morph", { 0.0f, 1.0f }, percent, [](const juce::String& s) { return parseNumber(s) / 100.0f; });
        morph->attachToCurrentValue(morphValue);
    }
    ~MorphNode() override
    {
        notifyListenersOfDeletion();
        morph->detachFromCurrentValue();
    }
    static const char* getPluginName() { return "Morph"; }
    juce::String getName() const override { return "Morph"; }
    juce::String getPluginType() override { return morphType; }
    BusLayout getBusses() const override { return {}; }
    int getNumOutputChannelsGivenInputs(int) override { return 0; }
    void getChannelNames(juce::StringArray*, juce::StringArray*) override {}
    void applyToBuffer(const tracktion::PluginRenderContext&) override {}
    void restorePluginStateFromValueTree(const juce::ValueTree& v) override { tracktion::copyPropertiesToCachedValues(v, morphValue); }
    // "macroID=value;..." per snapshot; empty until stored.
    static juce::Identifier snapshotID(bool b) { return b ? "composerSnapshotB" : "composerSnapshotA"; }
    std::map<juce::String, float> snapshot(bool b) const
    {
        std::map<juce::String, float> values;
        for (const auto& token : juce::StringArray::fromTokens(state[snapshotID(b)].toString(), ";", {}))
            if (token.containsChar('=')) values[token.upToFirstOccurrenceOf("=", false, false)] = token.fromFirstOccurrenceOf("=", false, false).getFloatValue();
        return values;
    }
    bool stored(bool b) const { return state.hasProperty(snapshotID(b)); }

    juce::CachedValue<float> morphValue;
    tracktion::AutomatableParameter::Ptr morph;
    float applied = -1.0f; // the morph value the macros were last set from (message thread)
};

inline tracktion::Plugin::Ptr createModulator(const juce::String& type, tracktion::PluginCreationInfo info)
{
    if (type == morphType) return new MorphNode(std::move(info));
    if (type == lfoType) return new LfoNode(std::move(info));
    if (type == envelopeType) return new EnvelopeNode(std::move(info));
    if (type == pumpType) return new PumpNode(std::move(info));
    return {};
}
}
