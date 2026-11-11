# D07 — Configurable audio output

Status: DONE — user confirmed tests passed on 2026-10-24. Depends on D04. Stop after D07.
Audio inputs, monitoring and the master channel arrived later in [D24](D24-Audio-Input.md) and
[D29](D29-Master-Track.md); this spec owns the output device configuration only.

## Acceptance

- Open Audio settings from the existing editor; select the native output device, active output channels, sample rate and buffer size.
- Apply changes immediately, with playback stopped before configuration. Do not open audio inputs or change the external MIDI destination.
- Restore audio settings on the same computer across app launches, separately from project state and musical undo history.
- Keep settings accessible when no audio device is available; report how to recover.
- Preserve existing MIDI editing, project persistence and transport behavior.

## Implementation

Reuse JUCE AudioDeviceSelectorComponent on Tracktion's existing AudioDeviceManager, with no input or MIDI controls, stereo channel pairs and visible rate/buffer controls. Tracktion already saves and restores device preferences; no second preference store or audio engine is introduced. None remains available in the native device selector. Device changes do not resume playback. The modal settings window protects device reconfiguration from playback commands and is destroyed before its session and LookAndFeel.

Scope: ProjectSession, MainComponent, TransportTests and roadmap/product documentation. No plugin hosting, audio import/editing, built-in synthesizer, track-model migration or dependency changes. The existing native AudioTrack foundation remains; full mixed-clip persistence and instrument routing belong to D08.

## Validation

- Build: Debug macOS arm64, local Tracktion 3.5.0 / JUCE 9.0.5. ComposerDAWApp, TransportTests, ProjectSessionTests, MidiEditingTests and TracktionProbe built successfully. No CMake or dependency changes.
- Automatic: final `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4 in 1.37 seconds (MidiEditing, ProjectSession, Transport, TracktionFeasibility).
- Native audio: `rtk proxy build-tracktion-matched/TransportTests_artefacts/Debug/TransportTests --audio-settings` passed outside the sandbox. Uses an isolated temporary preferences directory; applies an available buffer size, then creates a second session and verifies output device, active channels, sample rate and buffer restoration. Checks output-only setup, saved-project cleanliness, existing note undo/redo, no implicit instrument, missing-clock error and settings access after closing the device. It does not establish persistence on a different computer or after physical device removal.
- Test development: the initial assertion that a fresh Edit must have no undo after pumping events was invalid: native initialization triggers Tracktion's deferred state ordering. The check now establishes native startup first, saves a note edit, and proves settings do not insert an intervening transaction or mark the saved project modified. No history-clearing workaround was added.
- Native MIDI: final `rtk proxy build-tracktion-matched/TransportTests_artefacts/Debug/TransportTests --loopback` passed outside the sandbox. Opening settings during playback stopped it, retained the MIDI destination and allowed explicit restart. Existing note-off/sustain, destination removal and two-track checks also passed. Observed interval 0.123993 seconds versus nominal 0.125. The first loopback run failed the existing note-order/bounded-interval assertion before the new settings step; a diagnostic rerun passed. Cause was not established; this is an unresolved intermittent timing/test result, not proof of reliable physical timing. Diagnostic timestamps remain in the test output.
- Sandbox: native audio was unavailable in the default sandbox (CoreMIDI `ffffd5af`, no native output); hardware-access checks were rerun outside it with approval.
- GUI: launched the rebuilt app; observed the Audio settings button and output-only selector with Mac mini Speakers, channels 1+2, 48000 Hz and 512 samples. Opened the buffer menu, dismissed it, closed with Escape and reopened settings. Screenshots: `.impeccable/review/d07-desktop.png` (1240×896), `.impeccable/review/d07-audio-settings.png` (482×239). No alternate output-device or channel gesture is claimed.
- Visual review: independent finish reviewer returned ship for the supplied native desktop/dialog captures, no material findings. Independent documentation comparison found no token/system change necessary; historical D02 DESIGN.md scope and geometry remain stale. Impeccable does not recognize native macOS in its platform catalog; no HTML detector or mobile metadata conversion was used.
- Graphify: used existing graph to locate owners; its health report includes one self-loop and collapsed relationships. Source inspection and runtime checks supply separate evidence. Graph was not rebuilt for this task.
- Documentation: roadmap now schedules D08 hybrid VST3/AU tracks, D09 CLAP integration, D10 MIDI acceptance, D06 chords, then D05 audio editing last. Product and README distinguish current device configuration from future instrument hosting. Local task/spec links checked.
- Listening, physical interface output/latency/unplug, exhaustive VoiceOver, minimum-window gestures, Release and Windows: not independently checked. User acceptance is recorded below; plugin sound requires D08/D09. D08 was not started.

## User acceptance

On 2026-10-24, the user confirmed D07 tests passed and requested DONE status. D07 is listed under DONE in TASKS.md. No individual hardware scenarios or measurements were specified; the independent evidence and limitations above remain unchanged.

## Manual acceptance

1. Open Audio settings. Confirm no audio-input or MIDI controls. Choose an output and channel pair, then a supported sample rate and buffer size.
2. Close/reopen settings and restart the app; confirm the chosen setup returns. Save/open/new composition must not change the computer's device settings.
3. During external MIDI playback, open settings: playback stops and held notes release. Closing settings does not restart playback; explicit Play still works with the selected MIDI destination.
4. Select no device, close settings, then reopen and recover without restarting. Disconnect/reconnect the interface and choose an available device; report device-specific behavior.
5. Verify keyboard access, Escape/close, minimum window size and physical audio output separately. Hearing an internal instrument requires D08/D09.
