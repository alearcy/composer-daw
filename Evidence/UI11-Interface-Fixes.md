# UI11 — Interface fixes · evidence

[Specification](../Specs/UI11-Interface-Fixes.md)

## Decisions

- 2026-12-01: items 3, 5, 6 and 7 settled in the interview: format display in the transport; hidden-note ticks on
  the grid edges; truncated text ends in "…" with a tooltip; counters update at the display frame rate during
  playback. Item 3 approved as variant A, C when narrow. Items 1 and 5 approved from the Claude Design mockup.
- A 32-bit device reads "32 bit", not "32F float": JUCE's bit depth (CoreAudio's physical format) does not say
  whether the format is float.
- The stock alert in `App.cpp` for a failed start stays: no window exists to host a box.

## Implementation

- Kit: `ComposerStyleDialog.{h,cpp}` holds `Dialog` / `ScopedDialog` in new files because `ComposerStyle.cpp`
  was already over 2,500 lines (2,645 at HEAD).
- Every `juce::AlertWindow` / `MessageBoxOptions` site in `Source/` is converted (about thirty-five); result
  numbers are kept. A second dialog over the same window is answered as cancelled so an owner's "awaiting an
  answer" flag cannot stay set.
- Tests that drove the stock modal alerts (`RackChecks`, `RackPresetChecks`, `BrowserChecks`, `ChordChecks`)
  now answer the kit dialog. The macro-count and chord-conflict answers used to be skipped silently in the
  headless run (no modal component was found); they now run.

## Evidence

- Build: `rtk proxy cmake --build build-tracktion-matched --parallel 12`; kit alone with `build-style-kit`.
- Automatic: `rtk proxy ctest --test-dir build-tracktion-matched -j4 --output-on-failure`: 63/63. New checks in
  `ChromeAndToolsChecks.h`: dialog (cover, size, button order, Return, Escape, outside click, refusal, text and
  choice answers, notice, dropped handle) and hidden-note ticks (visible, bottom, top, left).
- Renders (`--render-commands`): `dialog-*.png` and `roll-ticks-*.png` match the mockup boards; copies in
  `UI/Library/snapshots/`.
- Observed, not explained: in `RackChecks`, pumping the message loop for 5–10 ms after a macro-count removal and
  its undo is followed by an extra undo step that touches `MIDICLIP.mute`. The check answers and undoes before
  any pump, as the real flow does.
- Not done: manual checks in the running app (counters in playback, sticky part names, truncated-label tooltip,
  the format display's click and a device change, each dialog by hand); CI on a pull request.
- 2026-12-02: the composer tested UI11 in the running app and confirmed it (manual checks closed). CI on a pull request still open.
