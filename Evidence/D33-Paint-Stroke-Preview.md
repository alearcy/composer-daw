# D33 — Paint stroke preview · evidence

[Specification](../Specs/D33-Paint-Stroke-Preview.md)

## Validation

2026-10-28, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `rtk cmake --build build-tracktion-matched --parallel 6` succeeded and
  `rtk ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4.
- `Tests/ChromeAndToolsChecks.h::checkPaintPreview` starts a Paint stroke with one-cell notes,
  verifies that the model is still empty (the stroke is a preview), verifies that note pixels are
  painted at the first and last crossed cells before release, then verifies that release commits
  the run.
- The existing Paint/Erase transaction checks still pass: one undo removes the whole run, redo restores
  it, and Paint never changes the armed tool.

Not claimed: native gestures, VoiceOver and listening. The composer's GUI acceptance is separate.
