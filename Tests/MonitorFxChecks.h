#pragma once
#include "HostedInstrumentChecks.h"
#include "MonitorGainEffect.h"

namespace composer
{
inline juce::PluginDescription instrumentFree(juce::PluginDescription d, const juce::String& name)
{
    d.name = name; d.fileOrIdentifier = "/test/" + name + ".vst3";
    return d;
}
inline void checkMonitorFx(const juce::File& directory)
{
    auto check = [](bool ok, const char* message) { if (!ok) throw std::runtime_error(message); };
    const auto settings = directory.getChildFile("MonitorFx");
    struct Audible : HeldNoteInstrument
    {
        void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& events) override
        {
            HeldNoteInstrument::processBlock(audio, events);
            if (held)
                for (int c = 0; c < audio.getNumChannels(); ++c)
                    juce::FloatVectorOperations::fill(audio.getWritePointer(c), 0.125f, audio.getNumSamples());
        }
    };
    const auto install = [](tracktion::Engine& engine)
    {
        engine.getPluginManager().createPluginInstance = [](const juce::PluginDescription& d, double, int, juce::String&)
            -> std::unique_ptr<juce::AudioPluginInstance>
        {
            if (d.isInstrument) return std::make_unique<Audible>();
            return std::make_unique<MonitorGainEffect>();
        };
    };
    tracktion::HostedAudioDeviceInterface::Parameters params;
    params.inputChannels = 0; params.outputChannels = 4;
    params.sampleRate = 48000; params.blockSize = 128;
    juce::PluginDescription effect, instrument;
    MonitorGainEffect().fillInPluginDescription(effect);
    HeldNoteInstrument().fillInPluginDescription(instrument);
    juce::File withChain = directory.getChildFile("d60-with.wav"), without = directory.getChildFile("d60-without.wav");
    {
        ProjectSession session(settings);
        auto& engine = *tracktion::Engine::getEngines()[0];
        install(engine);
        auto& audioIO = engine.getDeviceManager().getHostedAudioDeviceInterface();
        audioIO.initialise(params);
        audioIO.prepareToPlay(params.sampleRate, params.blockSize);
        check(session.initialisePlayback().wasOk(), "D60: prepare the software device");
        auto& fx = session.monitorFx();
        fx.refreshDevice();
        const auto pairs = fx.pairs();
        check(pairs.size() == 2 && pairs[0].available && pairs[1].index == 1, "D60: one Monitor FX chain per stereo output pair");
        check(!fx.enabled() && session.masterOutputPair() == 0, "D60: Monitor starts off; master feeds 1-2");

        std::vector<juce::ValueTree> notes;
        check(session.loadInstrument(instrument).wasOk() && session.addNotes({{0, 8, 60, 100}}, notes).wasOk(), "D60: audible fixture");
        const auto couldUndo = session.canUndo();
        check(session.save(directory.getChildFile("MonitorFx.composer")).wasOk(), "D60: save the fixture");

        juce::AudioBuffer<float> buffer(4, params.blockSize);
        juce::MidiBuffer midi;
        const auto peak = [&](int channel)
        {
            float result = 0;
            for (int i = 0; i < 24; ++i)
            {
                buffer.clear(); midi.clear(); audioIO.processBlock(buffer, midi);
                result = std::max(result, buffer.getMagnitude(channel, 0, buffer.getNumSamples()));
            }
            return result;
        };
        check(session.seek(0).wasOk() && session.play().wasOk(), "D60: play");
        fx.setEnabled(false);
        const float dry = peak(0);
        check(dry > 0.01f && peak(2) == 0, "D60: Monitor off, the master plays only on its route");
        fx.setEnabled(true);
        check(std::abs(peak(0) - dry) < 1e-4f && std::abs(peak(2) - dry) < 1e-4f, "D60: Monitor on, every pair receives the master");

        check(fx.addPlugin(pairs[0], effect).wasOk(), "D60: load a Monitor FX on 1-2");
        check(std::abs(peak(0) - dry * 4) < 1e-4f && std::abs(peak(2) - dry) < 1e-4f, "D60: each pair plays the master through its own chain");
        check(std::abs(fx.compensationSeconds() - 0.01) < 1e-9 && fx.latencySamples(pairs[0]) == 480, "D60: pair latency is reported");
        for (auto& input : engine.getDeviceManager().getMidiInDevices())
            check(std::abs(input->getManualAdjustmentMs() + 10.0) < 1e-6, "D60: MIDI takes move earlier by the chain latency");
        // The transport position advances on the message thread, so place it past the latency first.
        check(session.seek(4).wasOk() && session.play().wasOk(), "D60: play from beat 4");
        check(std::abs(session.positionInBeats() - session.displayPositionInBeats() - 0.02) < 1e-6,
              "D60: the playhead display trails by the chain latency (10 ms = 0.02 beat at 120 BPM)");

        fx.setSlotBypassed(pairs[0], 0, true);
        check(std::abs(peak(0) - dry) < 1e-4f && fx.compensationSeconds() == 0, "D60: slot bypass restores the dry signal");
        fx.setSlotBypassed(pairs[0], 0, false);
        fx.setEnabled(false);
        check(std::abs(peak(0) - dry) < 1e-4f && peak(2) == 0 && fx.compensationSeconds() == 0, "D60: Monitor off restores the master's own route");
        fx.setEnabled(true);
        check(std::abs(peak(0) - dry * 4) < 1e-4f, "D60: Monitor on processes again");
        fx.setPairName(pairs[1], "Headphones");
        check(fx.pairName(pairs[1]) == "Headphones" && fx.pairName(pairs[0]) == "Outputs 1-2", "D60: outputs can be renamed");
        check(!session.isModified() && session.canUndo() == couldUndo, "D60: Monitor FX edits stay out of the document and its history");
        session.stop();

        // The master's own route moves: routed to 3-4, Monitor still feeds every pair from it.
        const auto master = session.masterTrackIdentity();
        for (const auto& output : session.audioOutputs())
            if (session.setAudioOutput(output.identifier, master).wasOk() && session.masterOutputPair() == 1) break;
        if (session.masterOutputPair() == 1)
        {
            fx.publish();
            check(session.seek(0).wasOk() && session.play().wasOk(), "D60: play with the master on 3-4");
            fx.setEnabled(false);
            const float dry34 = peak(2);
            check(dry34 > 0.01f && peak(0) == 0, "D60: Monitor off, the master plays only on 3-4");
            fx.setEnabled(true);
            check(std::abs(peak(0) - dry34 * 4) < 1e-4f && std::abs(peak(2) - dry34) < 1e-4f, "D60: Monitor follows the master's route");
            session.stop();
        }
        check(session.undo() || session.masterOutputPair() == 0, "D60: master back on 1-2");

        // Never rendered: an offline render with the chain engaged equals one without it.
        auto& edit = *engine.getActiveEdits().getEdits()[0];
        check(tracktion::Renderer::renderToFile(edit, withChain, false), "D60: render with Monitor FX engaged");
        fx.removePlugin(pairs[0], 0);
        check(tracktion::Renderer::renderToFile(edit, without, false), "D60: render without Monitor FX");

        check(fx.addPlugin(pairs[1], effect).wasOk() && fx.addPlugin(pairs[1], instrumentFree(effect, "Second")).wasOk()
              && fx.addPlugin(pairs[1], instrumentFree(effect, "Third")).wasOk(), "D60: three Monitor FX on 3-4");
        const auto order = [&] { juce::StringArray names; for (const auto& slot : fx.chain(pairs[1])->slots) names.add(slot.description.name); return names; };
        fx.movePluginTo(pairs[1], 0, 3);
        check(order() == juce::StringArray { "Second", "Third", "D60 monitor gain" }, "D60: dragging a slot to the end reorders the chain");
        fx.movePluginTo(pairs[1], 2, 0);
        fx.removePlugin(pairs[1], 2); fx.removePlugin(pairs[1], 1);
        check(order() == juce::StringArray { "D60 monitor gain" }, "D60: dragging it back to the top restores the order");
        dynamic_cast<MonitorGainEffect&>(*fx.chain(pairs[1])->slots[0].instance).gain = 2.0f;
        fx.setSlotBypassed(pairs[1], 0, true);
        fx.setEnabled(false);
        engine.getPluginManager().createPluginInstance = {};
    }
    {
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        std::unique_ptr<juce::AudioFormatReader> a(formats.createReaderFor(withChain)), b(formats.createReaderFor(without));
        check(a != nullptr && b != nullptr && a->lengthInSamples == b->lengthInSamples && a->lengthInSamples > 0, "D60: both renders exist");
        juce::AudioBuffer<float> x(static_cast<int>(a->numChannels), static_cast<int>(a->lengthInSamples)), y(x);
        a->read(&x, 0, x.getNumSamples(), 0, true, true);
        b->read(&y, 0, y.getNumSamples(), 0, true, true);
        bool same = x.getMagnitude(0, x.getNumSamples()) > 0;
        for (int c = 0; c < x.getNumChannels() && same; ++c)
            same = std::memcmp(x.getReadPointer(c), y.getReadPointer(c), sizeof(float) * static_cast<size_t>(x.getNumSamples())) == 0;
        check(same, "D60: the render is bit-identical with and without Monitor FX");
    }
    {
        // Machine state: a new session on the same settings brings the chain back, plugin state included.
        ProjectSession session(settings);
        auto& engine = *tracktion::Engine::getEngines()[0];
        install(engine);
        auto& audioIO = engine.getDeviceManager().getHostedAudioDeviceInterface();
        audioIO.initialise(params);
        audioIO.prepareToPlay(params.sampleRate, params.blockSize);
        check(session.initialisePlayback().wasOk(), "D60: prepare the device again");
        auto& fx = session.monitorFx();
        fx.refreshDevice();
        const auto pairs = fx.pairs();
        const auto* chain = pairs.size() == 2 ? fx.chain(pairs[1]) : nullptr;
        check(chain != nullptr && chain->slots.size() == 1 && chain->slots[0].bypassed && chain->slots[0].instance != nullptr,
              "D60: chains and bypass survive a restart");
        check(dynamic_cast<MonitorGainEffect&>(*chain->slots[0].instance).gain == 2.0f, "D60: plugin state survives a restart");
        check(!fx.enabled() && chain->name == "Headphones", "D60: Monitor on/off and output names survive a restart");
        check(session.open(directory.getChildFile("MonitorFx.composer")).wasOk() && !session.isModified()
              && fx.chain(pairs[1]) != nullptr, "D60: opening a document leaves Monitor FX unchanged and the document clean");

        // A device without outputs 3-4 keeps that chain, unavailable, and gives it back on return.
        params.outputChannels = 2;
        audioIO.initialise(params);
        audioIO.prepareToPlay(params.sampleRate, params.blockSize);
        fx.refreshDevice();
        const auto narrow = fx.pairs();
        check(narrow.size() == 2 && narrow[0].available && !narrow[1].available && fx.chain(narrow[1])->slots[0].instance == nullptr,
              "D60: a missing pair keeps its chain as unavailable");
        params.outputChannels = 4;
        audioIO.initialise(params);
        audioIO.prepareToPlay(params.sampleRate, params.blockSize);
        fx.refreshDevice();
        const auto back = fx.pairs();
        check(back.size() == 2 && back[1].available && fx.chain(back[1])->slots[0].instance != nullptr
              && dynamic_cast<MonitorGainEffect&>(*fx.chain(back[1])->slots[0].instance).gain == 2.0f,
              "D60: the returning pair reactivates its chain with its plugin state");
        fx.removePlugin(back[1], 0);
        fx.setPairName(back[1], {});
        engine.getPluginManager().createPluginInstance = {};
    }
    std::cout << "D60 Monitor FX per-pair chains, on/off, latency, follows the master, never rendered, persistence, missing pair PASS; "
                 "GUI gestures, real plugins, listening and hardware NOT VERIFIED" << std::endl;
}
}
