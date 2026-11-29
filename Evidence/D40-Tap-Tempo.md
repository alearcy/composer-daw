# D40 — Tap tempo · evidence

[Specification](../Specs/D40-Tap-Tempo.md)

## Validation

2026-10-28, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `rtk cmake --build build-tracktion-matched --parallel 6` succeeded;
  `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 5/5.
- `Tests/TapTempoChecks.h` (Transport): last-four averaging, 3 s reset, backwards clock, clamp;
  120/60/240 BPM for 0.5 s taps in quarter/quaver/minim units; 100 BPM at beat 8 with position kept;
  two sequences undo in two steps; a sequence tapped with the message loop running is one undo step; 6/8 quaver taps; note trigger takes only its note-on/off, taps on
  the message timestamp; CC taps only crossing up through 64; trigger persists, clearing persists;
  hosted-clock playback: tapping keeps the transport playing, beat unchanged, then advancing at 80 BPM,
  one undo.
- `Tests/CommandChecks.h`: 105 actions; the three tap actions are in Commands search; Shift+T shown in
  the TAP tooltip; Clear disabled without a trigger; Tap tempo taps and flashes TAP.
- Native software MIDI (not in ctest): `TransportTests --tap-midi` — learning picks the CoreMIDI
  source's note; four taps 0.4 s apart give 149.68 BPM; the trigger never reaches the monitored
  track's output, another note does; after clearing, the trigger note passes again.
- GUI launch: app starts with TAP right of the BPM field (`UI/.impeccable/review/d40-transport.png`).

Not claimed: GUI gestures (click, right-click menu, flash, Escape), key presses, hardware MIDI,
listening during a tap in playback, Release and Windows.
