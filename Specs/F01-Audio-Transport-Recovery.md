# F01 — Audio output and transport recovery

Status: DONE — user confirmed the fix works on 2026-10-26.

## Manual confirmation checklist (reference)

1. Save work, quit and reopen `Composer DAW.app`. Before loading a VI, open Audio settings and press Test; confirm sound on the selected output.
2. Close settings and press Play: the playhead must advance even without an instrument.
3. Load a VI and notes. Repeatedly change the track's audio output/default and press Play; verify intended-channel sound without another edit.
4. Change device/buffer/rate, then repeat Test and Play. Select no device and recover through settings. If Test is still silent, record the device, selected channel pair, rate/buffer and whether the playhead advances; that physical symptom remains open.

## Evidence

[History and evidence](../Evidence/F01-Audio-Transport-Recovery.md).
