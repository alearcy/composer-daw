# D41 — Conductor: tap-driven tempo following · evidence

[Specification](../Specs/D41-Conductor.md)

## Validation

2026-10-29, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `rtk cmake --build build-tracktion-matched --parallel 6` succeeded;
  `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 5/5.
- `Tests/ConductorChecks.h` (Transport): tap on the last beat updates it; open pass ramps and holds,
  suspending later changes; closing restores the original tempo and keeps later changes; restore inside
  a ramp keeps ramping; linear ramps read in beats. Hosted playback: stopped taps change nothing; taps
  at beats 5, 6, 7 give `120@0, 100@5.5, 150@6 ramp, 120@7` with the transport running; a pause over
  3 s closes the pass with the restore at beat 8 and `90@40` back; stop closes a second pass; each pass
  is one undo step.
- `Tests/CommandChecks.h`: 106 actions; Conductor in Commands search, COND tooltip names it, the
  command toggles session and button.
- GUI launch: COND right of TAP (`UI/.impeccable/review/d41-transport.png`).

- 2026-10-29 fix (composer report: a held note re-struck on every tap): `checkConductorHeldNote`
  plays one 48-beat note through a hosted test instrument and taps five times; one note-on.

Not claimed: GUI gestures and key presses, the loop-wrap close in a live loop (condition covered only
by code path), MIDI hardware taps, listening to ramps during playback, Release and Windows.
