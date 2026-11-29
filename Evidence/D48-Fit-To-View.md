# D48 — Fit to width and fit to height (W/H) in both surfaces · evidence

[Specification](../Specs/D48-Fit-To-View.md)

## Validation

2026-10-30, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `cmake --build build-tracktion-matched --parallel 6` succeeded and
  `ctest --test-dir build-tracktion-matched --output-on-failure` passed 5/5.
- `Tests/FitViewChecks.h` covers: bar thinning (stride, new-meter bar kept); one key dispatching to
  the enabled command of the focused surface; arrangement zoom, fit width to the last part end and
  toggle back to zoom and scroll, refit after an intermediate zoom; fit height on a selected range
  sharing one height in one undo step, toggle back; W and H toggling independently in any order and
  both still lit and toggling back after save and reopen (2026-10-31); zoom clamping,
  reset on a new document and save/reopen; piano-roll fit height no-op on a narrow range, fit to
  pitches 36–84 in view, toggle back; fit width of the whole part and toggle back.
- `CommandChecks` (165 actions, defaults without silent conflicts); the menu-bar check now expects File, Edit, View.

Not claimed: native GUI launch and gestures, Release and Windows.
