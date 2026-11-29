# D47 — Legato with tick overlap; overlap only between different pitches · evidence

[Specification](../Specs/D47-Legato.md)

## Revision 2026-11-13 (D102)

Legato moved from the MIDI editor toolbar into the MIDI functions drawer (D102): an Overlap slider and
Apply with a live preview. The rule, the setting and the command are unchanged; the toolbar button,
label and field below are retired.

## Validation

2026-10-30, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `rtk cmake --build build-tracktion-matched --parallel 6` succeeded and
  `rtk ctest --test-dir build-tracktion-matched --output-on-failure` passed 5/5.
- `Tests/MultiPartChecks.h::legato` covers: the 0–960 range and persistence; disabled without a
  selection; a chord moving to the next attack + 120 ticks; a long note cut at an unselected
  same-pitch note; the overlap stopped at the next same-pitch note; last attack and unselected notes
  unchanged; a second part computed on its own; one undo step.
- `CommandChecks` (159 actions) and the Edit-menu check include Legato.

Not claimed: native GUI gestures on the toolbar button and field, listening, Release and Windows.
