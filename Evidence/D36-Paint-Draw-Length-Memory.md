# D36 — Separate Paint and Draw note lengths · evidence

[Specification](../Specs/D36-Paint-Draw-Length-Memory.md)

## Validation

2026-10-28, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `rtk cmake --build build-tracktion-matched --parallel 6` succeeded and
  `rtk ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4.
- `Tests/ChromeAndToolsChecks.h::checkPaintDrawLengthMemory` covers: a Draw drag remembers 0.75
  beats; switching to Paint changes the proposal and ghost to the Durata value of 1 beat; a Paint
  insertion uses 1 beat; switching back to Draw restores 0.75 and a Draw click uses it. The same test
  verifies both ghosts and the inserted note lengths.
- The existing D32 entry checks and D33 Paint-preview check still pass.

Not claimed: native gestures, VoiceOver, listening, Release and Windows. The composer's GUI acceptance
is separate.
