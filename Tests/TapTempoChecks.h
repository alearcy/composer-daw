#pragma once
#include "TapTempo.h"
// D40 — tap tempo: averaging, denominator units, one undo per sequence, the MIDI trigger and taps
// during hosted playback.

static bool tapNear(double a, double b, double tolerance = 1.0e-6) { return std::abs(a - b) < tolerance; }

static void tapSequence(ProjectSession& session, double start, double interval, int taps)
{
    for (int i = 0; i < taps; ++i) require(session.tapTempo(start + i * interval).wasOk(), "Tap accepted");
}

static void checkTapArithmetic()
{
    composer::tap::Sequence sequence;
    require(!sequence.bpm(4), "One tap has no tempo");
    for (double t : { 10.0, 10.5, 11.0, 11.5 }) sequence.add(t);
    require(tapNear(*sequence.bpm(4), 120) && tapNear(*sequence.bpm(8), 60) && tapNear(*sequence.bpm(2), 240),
            "0.5 s taps: 120 in quarters, 60 when a tap is a quaver, 240 when it is a minim");
    for (double t : { 12.0, 12.5, 13.0, 13.4 }) sequence.add(t);
    require(sequence.taps() == 5 && tapNear(*sequence.bpm(4), 60.0 / 0.475, 0.006), "Only the last four intervals are averaged");
    sequence.add(16.5);
    require(sequence.taps() == 1, "A pause over 3 s starts a new sequence");
    sequence.add(16.4);
    require(sequence.taps() == 1, "A clock going backwards starts a new sequence");
    sequence.add(16.41);
    require(tapNear(*sequence.bpm(4), 300), "Results are clamped to 300 BPM");

    const composer::tap::Trigger cc { "Pedal board", 3, 64, true };
    require(composer::tap::Trigger::fromString(cc.toString()) == cc && !composer::tap::Trigger::fromString("junk")
                && !composer::tap::Trigger::fromString("Dev\n17\n60\nnote"),
            "The stored trigger round-trips and invalid text is refused");
}

static void checkTapSession(const juce::File& directory)
{
    const auto settings = directory.getChildFile("TapTempo");
    {
        ProjectSession session(settings);
        require(session.newComposition().wasOk() && session.seek(8).wasOk(), "Tap fixture");
        tapSequence(session, 100, 0.6, 4);
        require(tapNear(session.tempo(), 100) && tapNear(session.positionInBeats(), 8, 1e-8) && !session.isPlaying(),
                "Four 0.6 s taps write 100 BPM at the playhead and keep the musical position");
        tapSequence(session, 105, 0.4, 3);
        require(tapNear(session.tempo(), 150), "A second sequence after a pause writes its own tempo");
        require(session.undo() && tapNear(session.tempo(), 100), "One undo restores the tempo between the sequences");
        require(session.undo() && tapNear(session.tempo(), 120) && !session.canUndo(), "One undo removes a whole sequence");
        // Tracktion's idle undo timer (350 ms) runs between real taps; it must not split a sequence.
        // The tempo is written at the second tap (100) and again at the fourth (112.5).
        juce::MessageManager::getInstance()->runDispatchLoopUntil(500);
        for (double t : { 150.0, 150.6, 151.2, 151.6 })
        {
            require(session.tapTempo(t).wasOk(), "Tap accepted");
            juce::MessageManager::getInstance()->runDispatchLoopUntil(500);
        }
        require(tapNear(session.tempo(), 112.5) && session.undo() && tapNear(session.tempo(), 120),
                "Taps with the message loop running are still one undo step");

        require(session.setTimeSignature(0, 6, 8).wasOk(), "6/8 fixture");
        tapSequence(session, 200, 0.5, 4);
        require(tapNear(session.tempo(), 60), "In 6/8 a tap is a quaver");

        require(!session.tapTrigger(), "No trigger by default");
        session.setTapTrigger(composer::tap::Trigger { "Keys", 1, 60, false });
        const auto on = juce::MidiMessage::noteOn(1, 60, 0.8f), off = juce::MidiMessage::noteOff(1, 60);
        require(session.tapTriggerWants(on) && session.tapTriggerWants(off)
                    && !session.tapTriggerWants(juce::MidiMessage::noteOn(1, 61, 0.8f))
                    && !session.tapTriggerWants(juce::MidiMessage::noteOn(2, 60, 0.8f))
                    && !session.tapTriggerWants(juce::MidiMessage::controllerEvent(1, 60, 127)),
                "Only the trigger note and its note-off are taken from the device");
        int flashes = 0;
        session.onTap = [&] { ++flashes; };
        for (int i = 0; i < 3; ++i)
        {
            auto note = on; note.setTimeStamp(300 + i * 0.25);
            session.receiveTapMidi(note);
            auto release = off; release.setTimeStamp(300.1 + i * 0.25);
            session.receiveTapMidi(release);
        }
        require(flashes == 3 && tapNear(session.tempo(), 120), "Note-ons tap on the message's own clock; note-offs do not");

        session.setTapTrigger(composer::tap::Trigger { "Pedal", 2, 64, true });
        for (auto [value, time] : std::initializer_list<std::pair<int, double>> { {127, 400}, {127, 400.2}, {0, 400.4}, {100, 401}, {0, 401.2}, {64, 401.5} })
        {
            auto message = juce::MidiMessage::controllerEvent(2, 64, value); message.setTimeStamp(time);
            session.receiveTapMidi(message);
        }
        // Taps at 400, 401 and 401.5 s average 0.75 s; in 6/8 that is 40 quarter BPM.
        require(flashes == 6 && tapNear(session.tempo(), 40), "A CC taps only when it crosses up through 64");
    }
    {
        ProjectSession session(settings);
        require(session.tapTrigger() == composer::tap::Trigger { "Pedal", 2, 64, true }, "The trigger survives restart");
        session.setTapTrigger(std::nullopt);
        require(!session.tapTriggerWants(juce::MidiMessage::controllerEvent(2, 64, 127)), "A cleared trigger takes nothing");
    }
    {
        ProjectSession session(settings);
        require(!session.tapTrigger(), "Clearing is stored too");
    }
}

static void checkTapDuringPlayback(const juce::File& directory)
{
    ProjectSession session(directory.getChildFile("TapPlayback"));
    auto& engine = *te::Engine::getEngines()[0];
    auto& io = engine.getDeviceManager().getHostedAudioDeviceInterface();
    te::HostedAudioDeviceInterface::Parameters params;
    params.inputChannels = 0; params.outputChannels = 2; params.sampleRate = 48000; params.blockSize = 512;
    io.initialise(params); io.prepareToPlay(48000, 512);
    require(session.initialisePlayback().wasOk(), "Hosted clock for tap playback");
    juce::MessageManager::getInstance()->runDispatchLoopUntil(120);
    require(session.initialisePlayback().wasOk(), "Settle hosted device notifications");
    juce::AudioBuffer<float> buffer(2, 512); juce::MidiBuffer midi;
    // The transport publishes its position on the message thread, so each render is followed by a pump.
    const auto render = [&](int blocks)
    {
        for (int i = 0; i < blocks; ++i) { buffer.clear(); midi.clear(); io.processBlock(buffer, midi); }
        juce::MessageManager::getInstance()->runDispatchLoopUntil(60);
    };
    require(session.seek(4).wasOk() && session.play().wasOk(), "Start hosted playback");
    // F06: under load the published position lags the rendered blocks, so wait for it, bounded.
    for (int i = 0; i < 200 && session.positionInBeats() <= 4; ++i) render(4);
    const auto before = session.positionInBeats();
    require(session.isPlaying() && before > 4, "Hosted transport advances");
    tapSequence(session, 500, 0.75, 3);
    require(session.isPlaying() && tapNear(session.tempo(), 80) && tapNear(session.positionInBeats(), before, 1e-6),
            "A tap during playback changes the tempo without stopping or jumping the beat");
    // Tracktion rebuilds the graph for the new tempo; the published position resumes a few pumps later.
    for (int i = 0; i < 200 && session.positionInBeats() <= before; ++i) render(4);
    require(session.isPlaying() && session.positionInBeats() > before, "Playback continues at the tapped tempo");
    session.stop();
    require(session.undo() && tapNear(session.tempo(), 120), "The playback sequence is one undo step");
}

static void checkTapTempo(const juce::File& directory)
{
    checkTapArithmetic();
    checkTapSession(directory);
    checkTapDuringPlayback(directory);
    std::cout << "D40 tap tempo PASS; MIDI hardware, key presses and listening NOT VERIFIED\n";
}
