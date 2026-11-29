# D37 — Note-driven part growth · evidence

[Specification](../Specs/D37-Note-Driven-Part-Growth.md)

## Implementation

- `ProjectSession::validateNoteFields` separates per-note validity from part bounds.
  `addNotes` and `editNotes` compute the resulting extent from every note in the part, grow the part
  once and shift local starts when the start moves. `applyNoteDrivenPartGrowth` performs the clip
  boundary move, `MidiSequence::moveAllBeatPositions` and the loop decision inside the same
  Tracktion transaction as the note change.
- `resizePart` keeps its manual trim guard. It now follows a loop only when that loop covered the
  whole part before the resize; a partial loop stays where the composer placed it.
- `NoteGestures.h` no longer caps the right edge at the part length. The left cap is the project
  origin (`partStart + earliest note start >= 0`).
- `PianoRoll` passes the selected part start into the gesture helpers, removes the right-edge
  duration caps from Draw/Paint/ghost/add-note, and derives the display shift and canvas width from
  the live preview. The part-end line, grid, ruler and note bounds share that shift.

## Validation

2026-10-28, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

Automatic evidence:

- `cmake --build build-tracktion-matched --parallel 6` succeeded.
- `ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4
  (`MidiEditing`, `ProjectSession`, `Transport`, `TracktionFeasibility`).
- `Tests/ChromeAndToolsChecks.h::checkNoteDrivenPartGrowth` covers a mouse drag past the end,
  arrow-key growth, the single undo/redo of note plus boundary, and the unchanged part start.
- `Tests/ProjectSessionTests.cpp` covers insertion past the end, left growth on a part away from
  zero with every local start shifted and absolute positions preserved, one-step undo/redo, the
  project-origin wall, the single undo of a group resize plus growth, and a whole-part loop
  following the new end.
- `UI/DESIGN.md` records the note-driven boundary rule.

Not claimed: native gestures, VoiceOver, listening, Release and Windows.
