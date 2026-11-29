# D91 — Visible zoom controls: fit buttons, scroll-bar zoom buttons, modifier-wheel zoom · evidence

[Specification](../Specs/D91-Zoom-Controls.md)

## Validation

2026-10-30, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `cmake --build build-tracktion-matched --parallel 6` succeeded and
  `ctest --test-dir build-tracktion-matched --output-on-failure` passed 5/5;
  `ctest --test-dir build-style-kit` passed 1/1 (new `minus`, `fitWidth`, `fitHeight` glyphs).
- `Tests/FitViewChecks.h::controls` covers: fit and scroll-bar zoom buttons present and placed
  (fits at the right of the tool row, −/+ ending the horizontal bar, vertical −/+ at the bottom of
  the vertical bar); fit width lighting its button, a later zoom darkening it; the + button
  zooming in; arrangement vertical zoom ×1.25 in one undo step and stopping at 24 px; ⌘-wheel
  zooming in whole steps and the plain wheel still scrolling; roll row steps stopping at 24 px and
  the roll fit lit state.
- `CommandChecks` (169 actions, defaults without silent conflicts).

The shared scroll bars live in `Source/ZoomScrollBars.h`; the viewports' built-in bars are off.

Not claimed: native GUI gestures and the look of the new controls (a launch was attempted but not
inspected), real trackpad/mouse wheel deltas, Release and Windows.
