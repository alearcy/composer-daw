# F01 — Audio output and transport recovery

Status: DONE — user confirmed the fix works on 2026-10-26.

## Report and acceptance

Intermittently Audio settings → Test is silent and Play cannot start; adding a VI appears to recover it. Changing a track output can disable Play again.

- Explicit Play works even without a VI, external MIDI route or audio clip, including an empty project. Silent content is not an unavailable transport.
- Finish pending device preparation before allocating playback/monitoring contexts. Device/output changes must not require an unrelated project edit.
- Missing/closed devices or zero active outputs report recovery through Audio settings. No automatic playback, instrument creation, new preference store or musical-history changes.
- Preserve shared Play/Stop command, shortcuts, text-field/modal context rules and independent per-track routing.

## Diagnosis and fix

`ProjectSession::canPlay` rejected all projects without a sounding source. Switching a track from external MIDI to audio could therefore disable both Play and the shared Play/Stop command; adding a VI satisfied the guard. Availability now follows Tracktion Edit playback capability, not content.

Tracktion's `audioDeviceAboutToStart` suspends engine callbacks and queues message-thread preparation. Previously `initialisePlayback` only checked whether a JUCE device pointer existed. It could return with pending preparation, leaving an allocated graph/clock stale. Initialization and the existing monitoring refresh now dispatch pending JUCE device notifications followed by Tracktion device updates, before using the context. No audio callback/DSP or dependency code changed.

The software-device clock test failed with `Empty transport advances on audio clock` when just these dispatch calls were removed; restoring them passed. The original content guard separately failed `Unvoiced MIDI tracks do not disable transport`. The physical intermittent Test-button silence has **not** been reproduced; JUCE mixes its test tone independently after the engine callback, so engine suspension alone does not prove the cause of that symptom.

## Validation — 2026-10-26

- Build: local Tracktion/JUCE pairing, Debug arm64; `cmake --build build-tracktion-matched --target TransportTests ProjectSessionTests ComposerDAWApp -j 4` passed.
- Automatic: `ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4. `Tests/AudioRecoveryChecks.h` drives the actual Tracktion DeviceManager/transport through its software HostedAudioDeviceInterface without pumping the message loop to hide deferred preparation: Test tone before VI loading, unvoiced transport clock, repeated default/explicit output changes with nonzero VI signal, 48 kHz/128 → 96 kHz/256 reconfiguration, saved-state/history preservation, absent-device error, reconnect without a musical edit, and playback after removing the last VI. Command/component checks cover Play availability without a VI. These are software output-buffer checks, not physical listening.
- Native automatic: `TransportTests --audio-settings` and `TransportTests --hosted` passed. Native clock, settings persistence, output routing, hosted notes and Stop/panic exercised; no listening claim.
- Targeted specialist: delegated a fresh read-only review to `dsp-engineer` instructions using `deepseek/deepseek-v4-flash-0731`, high reasoning. Static review supported device-preparation ordering and removal of content-based transport gating. Its claimed compile blocker for `dispatchPendingMessages()` was rejected: this public method is inherited from JUCE `ChangeBroadcaster` (`juce_events/broadcasters/juce_ChangeBroadcaster.h:93`), and the actual paired build/tests passed. No specialist runtime or listening evidence claimed.
- GUI: the already-running old app was left untouched to preserve unsaved work. No new native gestures or launch claimed; restart the rebuilt app before manual testing.
- Listening and physical interface/unplug/latency: not tested.

## User acceptance — 2026-10-26

The user confirmed “confermo che funziona” after being asked to retry Test and track-output changes. F01 is closed on this manual acceptance. No device configuration, exhaustive checklist, unplug or latency measurements were specified; the independent validation limits above remain unchanged.

## Manual confirmation checklist (reference)

1. Save work, quit and reopen `Composer DAW.app`. Before loading a VI, open Audio settings and press Test; confirm sound on the selected output.
2. Close settings and press Play: the playhead must advance even without an instrument.
3. Load a VI and notes. Repeatedly change the track's audio output/default and press Play; verify intended-channel sound without another edit.
4. Change device/buffer/rate, then repeat Test and Play. Select no device and recover through settings. If Test is still silent, record the device, selected channel pair, rate/buffer and whether the playhead advances; that physical symptom remains open.
