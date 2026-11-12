#pragma once
#include "HostedInstrumentChecks.h"

namespace composer
{
// Exercise the real DeviceManager/transport with a software audio device, not
// a standalone graph. No message-loop pumping may hide pending device work.
inline void checkAudioRecovery(const juce::File& directory)
{
    auto check = [](bool ok, const char* message) { if (!ok) throw std::runtime_error(message); };
    ProjectSession session(directory.getChildFile("Recovery"));
    auto& engine = *tracktion::Engine::getEngines()[0];
    auto& devices = engine.getDeviceManager();
    auto& audioIO = devices.getHostedAudioDeviceInterface();
    tracktion::HostedAudioDeviceInterface::Parameters params;
    params.inputChannels = 0; params.outputChannels = 4;
    params.sampleRate = 48000; params.blockSize = 128;
    audioIO.initialise(params);
    audioIO.prepareToPlay(params.sampleRate, params.blockSize);
    check(session.initialisePlayback().wasOk(), "Prepare software audio device");
    check(devices.getSampleRate() == params.sampleRate && devices.getBlockSize() == params.blockSize,
        "Initialisation completes pending audio preparation before returning");

    juce::AudioBuffer<float> buffer(4, params.blockSize);
    juce::MidiBuffer midi;
    auto render = [&](int count)
    {
        float peak = 0;
        for (int i = 0; i < count; ++i)
        {
            buffer.clear(); midi.clear(); audioIO.processBlock(buffer, midi);
            peak = std::max(peak, buffer.getMagnitude(0, buffer.getNumSamples()));
        }
        return peak;
    };
    devices.deviceManager.playTestSound();
    check(render(32) > 0, "JUCE Test produces output before loading any instrument");
    render(600); // Drain the test tone before measuring instrument output.
    check(session.canPlay() && session.play().wasOk(), "Unvoiced MIDI tracks do not disable transport");
    render(32);
    auto& edit = *engine.getActiveEdits().getEdits()[0];
    check(session.isPlaying() && edit.getTransport().getCurrentPlaybackContext()->getPosition().inSeconds() > 0,
        "Empty transport advances on audio clock");
    // Monitoring is a live MIDI route change: toggling it must not halt playback.
    session.setAutoMonitoring(composer::ProjectSession::AutoMonitoring::manual); // D67: Auto behaves as Off
    check(!session.monitoring(), "Monitoring starts off");
    session.setMonitoring(true);
    check(session.monitoring() && session.isPlaying(), "Enabling monitoring keeps playback running");
    render(8);
    check(session.isPlaying(), "Playback still advances after enabling monitoring");
    session.setMonitoring(false);
    check(!session.monitoring() && session.isPlaying(), "Disabling monitoring keeps playback running");
    session.undo();
    check(session.monitoring(), "Undoing a monitoring toggle restores the previous live route");
    check(session.play().wasOk(), "D67 play again (undo stops the transport)");
    session.setMonitorMode(composer::ProjectSession::MonitorMode::automatic);
    check(!session.monitoring(), "D67 Auto under Manual is off");
    check(session.isPlaying(), "D67 Auto under Manual keeps playback running");
    check(session.selectTrack(0), "D67 select the first track");
    session.setAutoMonitoring(composer::ProjectSession::AutoMonitoring::onArmOrSelection);
    check(session.monitoring(session.trackIdentity(0)), "D67 the selected Auto track monitors");
    render(8);
    check(session.isPlaying(), "D67 automatic monitoring of the selected track keeps playback running");
    session.setAutoMonitoring(composer::ProjectSession::AutoMonitoring::manual);
    // A send-level knob is a parameter edit, so it must not halt playback like a chain change.
    check(session.addFxTrack().wasOk(), "Create an FX return while stopped");
    const auto sendSource = session.trackIdentity(0);
    check(session.setSend(sendSource, 0, true, -6.0, false).wasOk(), "Create a post-fader send");
    check(session.seek(0).wasOk() && session.play().wasOk(), "Play before editing the send");
    render(8);
    check(session.isPlaying(), "Playback runs before the send edit");
    check(session.setSend(sendSource, 0, true, -12.0, false).wasOk() && session.isPlaying(),
        "Changing a send level keeps playback running");
    check(session.setSend(sendSource, 0, false, -12.0, false).wasOk() && session.isPlaying(),
        "Muting a send keeps playback running");
    render(8);
    check(session.isPlaying(), "Playback still advances after the send level edits");
    // Crossing the fader moves the plugin in the chain, which is a structural change.
    check(session.setSend(sendSource, 0, true, -12.0, true).wasOk(), "Move the send before the fader");
    check(session.sends(sendSource).front().preFader, "The send is now pre-fader");
    session.stop();
    // Creating the FX return moved the active track; restore the hybrid track and its part.
    check(session.selectTrack(0), "Return to the hybrid track after the send checks");
    const auto partsAfterSends = session.parts();
    check(!partsAfterSends.empty() && session.selectPart(partsAfterSends.front().identity),
        "Reselect the MIDI part after the send checks");

    struct AudibleInstrument : HeldNoteInstrument
    {
        void processBlock(juce::AudioBuffer<float>& audio, juce::MidiBuffer& events) override
        {
            HeldNoteInstrument::processBlock(audio, events);
            if (held)
                for (int c = 0; c < audio.getNumChannels(); ++c)
                    juce::FloatVectorOperations::fill(audio.getWritePointer(c), 0.125f, audio.getNumSamples());
        }
    };
    engine.getPluginManager().createPluginInstance = [](const juce::PluginDescription&, double, int, juce::String&)
        -> std::unique_ptr<juce::AudioPluginInstance> { return std::make_unique<AudibleInstrument>(); };
    juce::PluginDescription description;
    HeldNoteInstrument().fillInPluginDescription(description);
    std::vector<juce::ValueTree> notes;
    check(session.loadInstrument(description).wasOk() && session.addNotes({{0, 8, 60, 100}}, notes).wasOk(),
        "Prepare audible software fixture");
    const auto outputs = session.audioOutputs();
    check(!outputs.empty(), "Software output groups available immediately");
    for (int pass = 0; pass < 4; ++pass)
    {
        check(session.setAudioOutput(pass % 2 == 0 ? outputs.back().identifier : juce::String()).wasOk(),
            "Change audio route without another musical edit");
        check(!session.isPlaying(), "Route change never auto-starts transport");
        check(session.seek(0).wasOk() && session.play().wasOk(), "Play immediately after audio route change");
        check(render(32) > 0 && session.isPlaying(), "Changed route renders audible signal and keeps playing");
        session.stop();
    }
    check(session.save(directory.getChildFile("AudioRecovery.composer")).wasOk(), "Save before device-only changes");
    const auto couldUndo = session.canUndo();
    const auto couldRedo = session.canRedo();
    params.sampleRate = 96000; params.blockSize = 256;
    audioIO.prepareToPlay(params.sampleRate, params.blockSize);
    buffer.setSize(4, params.blockSize);
    check(session.seek(0).wasOk() && session.play().wasOk(), "Play immediately after device format change");
    check(devices.getSampleRate() == params.sampleRate && devices.getBlockSize() == params.blockSize,
        "Playback drains pending rate/block preparation");
    check(render(32) > 0 && session.isPlaying(), "Reconfigured audio device produces signal");
    session.stop();
    check(!session.isModified() && session.canUndo() == couldUndo && session.canRedo() == couldRedo,
        "Clock preparation and playback preserve saved state and musical history");
    devices.deviceManager.closeAudioDevice();
    check(session.play().failed() && !session.isPlaying(), "Missing device reports an error without starting transport");
    devices.deviceManager.restartLastAudioDevice();
    check(session.seek(0).wasOk() && session.play().wasOk() && render(32) > 0,
        "Device reconnect recovers without loading or editing an instrument");
    session.stop();
    check(session.removeInstrument().wasOk() && session.canPlay() && session.play().wasOk(),
        "Removing last instrument does not disable transport");
    render(8); session.stop();
    engine.getPluginManager().createPluginInstance = {};
}
}
