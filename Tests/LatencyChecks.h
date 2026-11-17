#pragma once
#include "ProjectSession.h"
#include "AudioSettingsPanel.h"
#include <limits>

namespace composer
{
inline void checkLatencySettings(const juce::File& directory)
{
    const auto check = [](bool ok, const char* message) { if (!ok) throw std::runtime_error(message); };
    const auto prefs = directory.getChildFile("Latency");
    {
        SparseInputState state;
        ProjectSession session(prefs);
        state.buffers = {64, 128, 256, 512}; state.buffer = 512;
        auto& engine = *tracktion::Engine::getEngines()[0];
        auto& manager = engine.getDeviceManager().deviceManager;
        manager.addAudioDeviceType(std::make_unique<SparseInputType>(state));
        manager.setCurrentAudioDeviceType("Hosted Device", true);
        check(session.initialisePlayback().wasOk(), "Prepare latency software device");
        check(session.currentBufferSize() == 512, "Normal buffer starts at 512");
        const auto target = session.selectedTrackIdentity();
        check(session.trackLatency(target).pdcWaitSamples == -1, "No allocated graph reports unavailable PDC wait");
        const auto file = directory.getChildFile("Latency.composer");
        check(session.save(file).wasOk(), "Save latency baseline");
        const auto undo = session.canUndo();
        check(session.setLowLatencyBufferSize(64).wasOk() && session.setLowLatencyEnabled(true).wasOk()
            && session.currentBufferSize() == 64 && session.lowLatencyEnabled(), "Manual mode reduces supported device buffer");
        check(!session.isModified() && session.canUndo() == undo, "Low-latency settings do not enter musical history");
        manager.closeAudioDevice();
        check(session.updateLowLatency().wasOk() && !session.lowLatencyEnabled(), "Disconnected mode is inactive");
        manager.restartLastAudioDevice();
        check(session.updateLowLatency().wasOk() && session.lowLatencyEnabled() && session.currentBufferSize() == 64,
            "Same-device reconnect resumes the requested mode");
        check(session.setLowLatencyEnabled(false).wasOk() && session.currentBufferSize() == 512,
            "Exit after reconnect restores the original normal buffer");
        check(session.setLowLatencyBufferSize(123).failed() && session.lowLatencyBufferSize() == 64,
            "Reject unsupported buffer without changing preference");
        state.failBuffer = 64;
        check(session.setLowLatencyEnabled(true).failed() && !session.lowLatencyEnabled()
            && session.currentBufferSize() == 512 && !session.lowLatencyRequested(), "Device failure rolls back setup and request");
        state.failBuffer = -1;
        check(session.setLowLatencyAutomatic(true).wasOk() && !session.lowLatencyEnabled(), "Automatic waits for a take");
        check(session.toggleRecordArm(target).wasOk() && !session.lowLatencyEnabled() && session.currentBufferSize() == 512,
            "Arming leaves the device alone");
        session.setTakeLowLatency(true);
        check(session.lowLatencyEnabled() && session.currentBufferSize() == 64, "A take activates buffer mode");
        check(session.setLowLatencyEnabled(false).failed(), "Automatic mode owns activation");
        session.setTakeLowLatency(false);
        check(!session.lowLatencyEnabled() && session.currentBufferSize() == 512, "The end of the take restores normal buffer");
        check(session.undo() && !session.lowLatencyEnabled() && session.currentBufferSize() == 512, "Undoing the arm keeps normal buffer");
        check(session.setTrackTimeOffsetMs(target, -12.5).wasOk() && session.trackTimeOffsetMs(target) == -12.5,
            "Signed track offset is applied");
        check(session.undo() && session.trackTimeOffsetMs(target) == 0 && session.redo()
            && session.trackTimeOffsetMs(target) == -12.5, "Offset uses Tracktion undo and redo");
        const auto part = session.selectedPart();
        const auto start = session.parts().front().start;
        check(session.save(file).wasOk() && session.newComposition().wasOk() && session.open(file).wasOk()
            && session.trackTimeOffsetMs(session.trackIdentity(0)) == -12.5
            && session.parts().front().start == start, "Offset round-trips without moving musical positions");
        for (double bad : {-1001.0, 1001.0, std::numeric_limits<double>::infinity(), std::numeric_limits<double>::quiet_NaN()})
            check(session.setTrackTimeOffsetMs(session.trackIdentity(0), bad).failed(), "Reject invalid offset");
        check(session.setLowLatencyAutomatic(false).wasOk() && session.setLowLatencyEnabled(true).wasOk(), "Manual mode for device change");
        auto setup = manager.getAudioDeviceSetup(); setup.bufferSize = 256;
        check(manager.setAudioDeviceSetup(setup, false).isEmpty() && session.updateLowLatency().wasOk(), "External buffer edit updates normal profile");
        check(session.setLowLatencyEnabled(false).wasOk() && session.currentBufferSize() == 256,
            "Exit respects the new normal device buffer");
        check(session.setLowLatencyAutomatic(true).wasOk(), "Persist activation preference");
        manager.closeAudioDevice();
        check(session.updateLowLatency().wasOk() && !session.lowLatencyEnabled(), "Disconnected device reports inactive");
    }
    {
        ProjectSession reopened(prefs);
        check(reopened.lowLatencyAutomatic() && reopened.lowLatencyBufferSize() == 64 && !reopened.lowLatencyEnabled(),
            "Application preferences survive session destruction; active mode is transient");
    }
    std::cout << "D38 latency settings, restoration and offset persistence PASS\n";
}
}
