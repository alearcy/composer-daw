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

## Manual acceptance

1. Open Audio settings. Confirm no audio-input or MIDI controls. Choose an output and channel pair, then a supported sample rate and buffer size.
2. Close/reopen settings and restart the app; confirm the chosen setup returns. Save/open/new composition must not change the computer's device settings.
3. During external MIDI playback, open settings: playback stops and held notes release. Closing settings does not restart playback; explicit Play still works with the selected MIDI destination.
4. Select no device, close settings, then reopen and recover without restarting. Disconnect/reconnect the interface and choose an available device; report device-specific behavior.
5. Verify keyboard access, Escape/close, minimum window size and physical audio output separately. Hearing an internal instrument requires D08/D09.

## Evidence

[History and evidence](../Evidence/D07-Audio-Output.md).
