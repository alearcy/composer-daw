# D35 — Multi-selection note fill · evidence

[Specification](../Specs/D35-Multi-Selection-Fill.md)

## Validation

2026-10-28, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

Automatic evidence:

- `rtk cmake --build build-tracktion-matched --parallel 6` succeeded and
  `rtk ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4.
- `rtk cmake --build build-style-kit --parallel 6` succeeded and
  `rtk ctest --test-dir build-style-kit --output-on-failure` passed 1/1.
- `Tests/ChromeAndToolsChecks.h::checkMultiSelectionFill` renders two shift-selected notes at
  different pitches and samples both fills as the selection colour; a third unselected note keeps the
  track colour.
- `Tests/TrackColourChecks.h` now samples a selected note as the selection fill instead of its track
  colour.
- `UI/ComposerStyleKit/Tests/StyleTests.cpp` checks that a selected note's fill pixel is
  `colours::oxblood`.

Not claimed: native gestures, VoiceOver, listening, Release and Windows. The composer's GUI acceptance
is separate.
