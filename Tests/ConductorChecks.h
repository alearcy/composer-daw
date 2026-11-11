#pragma once
#include "Conductor.h"
// D41 — Conductor: punch-and-restore arithmetic, then a hosted-playback pass with one undo step.

static void checkConductorArithmetic()
{
    using composer::conductor::Point;
    const std::vector<Point> original { { 0, 120 }, { 5.5, 100 }, { 40, 90 } };
    std::vector<Point> taps;
    composer::conductor::addTap(taps, 5, 150);
    composer::conductor::addTap(taps, 6, 130);
    composer::conductor::addTap(taps, 6, 120);
    require(taps.size() == 2 && taps.back().bpm == 120, "A tap on the last tapped beat updates it");
    require(composer::conductor::punch(original, taps, std::nullopt)
                == std::vector<Point> { { 0, 120 }, { 5, 150, 0.0f }, { 6, 120, 1.0f } },
            "An open pass ramps between taps, holds the last one and suspends later originals");
    require(composer::conductor::punch(original, taps, 7.0)
                == std::vector<Point> { { 0, 120 }, { 5, 150, 0.0f }, { 6, 120 }, { 7, 100 }, { 40, 90 } },
            "Closing restores the original tempo after the last tap; originals inside the region are replaced");
    const std::vector<Point> ramp { { 0, 100, 0.0f }, { 8, 140 } };
    require(tapNear(composer::conductor::bpmAt(ramp, 2), 110) && tapNear(composer::conductor::bpmAt(ramp, 9), 140),
            "A linear ramp is read in beats");
    require(composer::conductor::punch(ramp, { { 1, 90 } }, 2.0)
                == std::vector<Point> { { 0, 100, 0.0f }, { 1, 90 }, { 2, 110, 0.0f }, { 8, 140 } },
            "A restore point inside a ramp keeps ramping to the original next point");
}

static void checkConductorPlayback(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("Conductor"));
    auto& engine = *te::Engine::getEngines()[0];
    auto& io = engine.getDeviceManager().getHostedAudioDeviceInterface();
    te::HostedAudioDeviceInterface::Parameters params;
    params.inputChannels = 0; params.outputChannels = 2; params.sampleRate = 48000; params.blockSize = 512;
    io.initialise(params); io.prepareToPlay(48000, 512);
    require(session.initialisePlayback().wasOk(), "Hosted clock for the conductor");
    juce::MessageManager::getInstance()->runDispatchLoopUntil(120);
    require(engine.getActiveEdits().getEdits().size() == 1, "One edit under test");
    auto& edit = *engine.getActiveEdits().getEdits()[0];
    edit.tempoSequence.insertTempo(te::BeatPosition::fromBeats(5.5), 100, 1.0f);
    edit.tempoSequence.insertTempo(te::BeatPosition::fromBeats(40), 90, 1.0f);
    const auto fixture = session.tempoPoints();
    require(fixture.size() == 3, "Tempo fixture");

    session.setConductorEnabled(true);
    require(session.seek(4).wasOk(), "Seek while stopped");
    tapSequence(session, 400, 0.5, 3);
    require(session.tempoPoints() == fixture, "Stopped, conductor taps do nothing");

    require(session.initialisePlayback().wasOk(), "Settle hosted device notifications");
    juce::AudioBuffer<float> buffer(2, 512); juce::MidiBuffer midi;
    // The transport publishes its position on the message thread, so each render is followed by a pump.
    const auto render = [&](int blocks)
    {
        for (int i = 0; i < blocks; ++i) { buffer.clear(); midi.clear(); io.processBlock(buffer, midi); }
        juce::MessageManager::getInstance()->runDispatchLoopUntil(60);
    };
    using composer::conductor::Point;
    // Each tap lands just after the next whole beat; the graph rebuild after a tempo write holds the
    // published position for a few pumps, so render until the playhead gets there.
    const auto conduct = [&](std::initializer_list<double> times)
    {
        require(session.play().wasOk(), "Start hosted playback");
        render(10);
        require(session.isPlaying(), "Hosted transport plays");
        for (auto time : times)
        {
            const auto target = std::floor(session.positionInBeats()) + 1.1;
            for (int i = 0; i < 200 && session.positionInBeats() < target; ++i) render(4);
            require(session.tapTempo(time).wasOk(), "Conductor tap");
            session.updateTapState(time);
        }
    };
    conduct({ 500, 500.4, 501 });
    const auto open = session.tempoPoints();
    // The first tap of a pass only starts it: the earlier 5.5 change stays, the later 40 one is suspended.
    require(session.isPlaying() && open == std::vector<Point> { { 0, 120 }, { 5.5, 100 }, { 6, 150, 0.0f }, { 7, 120 } },
            "Taps during playback write ramps on whole beats, suspend later changes and keep the transport running");
    session.updateTapState(501 + composer::tap::resetSeconds + 0.5);
    const auto firstPass = session.tempoPoints();
    require(session.isPlaying()
                && firstPass == composer::conductor::punch(fixture, { open[2], open[3] }, 8)
                && firstPass.back() == Point { 40, 90 },
            "A pause over 3 s closes the pass and restores the original tempo one beat after the last tap");
    session.stop();
    require(session.seek(10).wasOk(), "Second pass position");
    conduct({ 600, 600.6 });
    session.stop();
    require(session.tempoPoints() != firstPass && session.tempoPoints().back() == Point { 40, 90 }, "Stopping closes the second pass");
    require(session.undo() && session.tempoPoints() == firstPass, "The second pass is its own undo step");
    require(session.undo() && session.tempoPoints() == fixture, "One undo removes the first pass");
    session.setConductorEnabled(false);
}

// A note held across conductor taps must sound once: a tempo write must not relocate the transport,
// which would make Tracktion re-strike every held note at each tap.
static void checkConductorHeldNote(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("ConductorHeldNote"));
    auto& engine = *te::Engine::getEngines()[0];
    HeldNoteInstrument* instrument = nullptr;
    engine.getPluginManager().createPluginInstance = [&](const juce::PluginDescription& description, double, int, juce::String&)
        -> std::unique_ptr<juce::AudioPluginInstance>
    {
        if (description.name != "D08 test instrument") return {};
        auto instance = std::make_unique<HeldNoteInstrument>();
        instrument = instance.get();
        return instance;
    };
    juce::PluginDescription description;
    HeldNoteInstrument().fillInPluginDescription(description);
    require(session.addPart(0, 0, 64).wasOk() && session.loadInstrument(description).wasOk() && instrument != nullptr,
            "Held-note part and instrument");
    std::vector<juce::ValueTree> added;
    require(session.addNotes({ { 0, 48, 60, 100 } }, added).wasOk(), "One long note");
    auto& io = engine.getDeviceManager().getHostedAudioDeviceInterface();
    te::HostedAudioDeviceInterface::Parameters params;
    params.inputChannels = 0; params.outputChannels = 2; params.sampleRate = 48000; params.blockSize = 512;
    io.initialise(params); io.prepareToPlay(48000, 512);
    require(session.initialisePlayback().wasOk(), "Hosted clock for the held note");
    juce::MessageManager::getInstance()->runDispatchLoopUntil(120);
    juce::AudioBuffer<float> buffer(2, 512); juce::MidiBuffer midi;
    const auto render = [&](int blocks)
    {
        for (int i = 0; i < blocks; ++i) { buffer.clear(); midi.clear(); io.processBlock(buffer, midi); }
        juce::MessageManager::getInstance()->runDispatchLoopUntil(60);
    };
    session.setConductorEnabled(true);
    require(session.seek(0).wasOk() && session.play().wasOk(), "Play the held note");
    render(10);
    require(session.isPlaying() && instrument->held && instrument->noteOns == 1, "The note sounds once");
    for (const double time : { 700.0, 700.5, 701.0, 701.4, 701.8 })
    {
        const auto target = std::floor(session.positionInBeats()) + 1.1;
        for (int i = 0; i < 200 && session.positionInBeats() < target; ++i) render(4);
        require(session.tapTempo(time).wasOk(), "Conductor tap over the held note");
        session.updateTapState(time);
        render(8);
    }
    require(session.tempoPoints().size() > 1, "The taps wrote tempo points");
    require(instrument->held && instrument->noteOns == 1, "Conductor taps never re-strike a held note");
    session.stop();
    render(4);
    session.setConductorEnabled(false);
    engine.getPluginManager().createPluginInstance = nullptr;
}

static void checkConductor(const juce::File& directory)
{
    checkConductorArithmetic();
    checkConductorPlayback(directory);
    checkConductorHeldNote(directory);
    std::cout << "D41 conductor PASS; GUI gestures, MIDI hardware and listening NOT VERIFIED\n";
}
