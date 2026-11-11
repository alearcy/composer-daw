# D37 — Note-driven part growth

Status: implemented 2026-10-28; automatic checks and build recorded below. Native GUI acceptance
remains the composer's separate evidence.

## Scope and decisions (composer, 2026-10-28)

- Moving, resizing, inserting, duplicating or pasting notes past the part end grows the part instead
  of stopping at the boundary ("muro").
- The part grows **right** to the furthest resulting note end, and **left** when the resulting note
  starts before the current part start, provided the part start is greater than zero.
- A part that already starts at project beat 0 cannot grow left: notes cannot enter a negative
  timeline. The gesture clamps there.
- Growing the start keeps every note's absolute musical position. The part start moves earlier and
  all local note starts shift by the same amount; unselected notes do not move in the project.
- The part end follows the note or group exactly; Snap applies to the gesture that moved the note,
  not to an extra rounding of the part boundary.
- Shortening a part through the ruler/arrangement still refuses a trim that would cut a note. Notes
  never shrink the part automatically.
- Note edit and part growth are **one undo step**, including when both the start and the length move.
- A loop that covered the whole part before the edit follows the new boundary. A partial loop is
  left untouched.
- The whole gesture set grows the part: mouse move, both note edges, arrow keys, the numeric note
  inspector, Draw, Paint, paste and duplicate.
- While a mouse preview moves notes before the part start, the piano-roll display shifts the new
  boundary into view and keeps the preview at its final local coordinates.
- There is no new maximum length beyond the existing engine limit (`1,000,000` beats).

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

## Invariants

- One Tracktion model and one undo history: a committed note movement and its part growth are one
  step; an invalid edit leaves both the model and the history untouched.
- A part start never becomes negative. A part at 0 keeps its start; its notes clamp at 0.
- Growing never changes another note's absolute position, pitch, velocity or duration.
- The left/right growth is a boundary operation, not a time stretch: note durations are unchanged.
- Existing save/open validation still rejects documents whose notes exceed their part.

## Out of scope

- Negative project timeline, automatic part shortening, controller-lane point growth, audio clips,
  native GUI acceptance, VoiceOver, listening, Release and Windows.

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
