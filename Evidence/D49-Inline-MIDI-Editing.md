# D49 — Minimal inline MIDI editing in the sequencer (notes, velocity) · evidence

[Specification](../Specs/D49-Inline-MIDI-Editing.md)

## Implementation

- `Source/InlineNotes.h`: fitted axis, one-semitone growth, whole-pixel part-body layout and velocity-lane mapping.
- Amendment: track axis, header keybed, grid, names, handles, edge cursor and the lollipop velocity drag.
- Second amendment: wheel pitch scroll, resizable velocity lane, `paintKeybed(..., compactLabels)` in
  the style kit for the narrow keybed's C names.
- Third amendment: notes clipped to the rows, Draw drag-to-length with Draw-length memory
  (`PianoRoll::rememberDrawLength` is public for it), the Durata box in the arrangement tool row.
- Fourth amendment: `Source/VelocityEntry.h` (readout text, targets, bubble, numeric field) shared by
  `PianoRoll::Velocity` and the inline lanes; `onReadout` from both surfaces to the status bar;
  `command::editVelocity`.
- `ProjectSession`: `inlineEditing` / `inlineVelocityLane` track properties, view state with no undo.
- `Arrangement::Timeline`: inline paint and note gestures. The piano roll owns the note selection;
  the arrangement reads it and replaces it through `selectedNotes` / `onSelectNotes`. A new
  `CommandContext::inlineNotes` routes Select all, Duplicate, Delete and Legato to that selection,
  while the arrangement tools and zoom keys stay active.
- Header: a notes toggle next to record/monitor, shown when the column has room; always available
  in the overflow menu, the track context menu and Commands.
- Copy/paste and quantise of notes do not exist as commands yet, so inline editing has none either.

## Validation

2026-10-30, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `cmake --build build-tracktion-matched --parallel 6` succeeded and
  `ctest --test-dir build-tracktion-matched --output-on-failure` passed 5/5.
- `Tests/InlineEditingChecks.h` covers: axis fit, empty part and one-semitone growth; mapping
  round-trip; toggles limited to MIDI-capable tracks, velocity lane gated by inline mode, save/reopen;
  in `MainComponent`: click selects into the shared selection, move in time and pitch as one undo
  step, right-edge resize, Draw on the grid cell, Erase stroke, Paint stroke as one undo step, lasso,
  Delete on the inline selection, velocity lane (a press off every dot does nothing; grabbing a dot
  selects its note and drags its velocity in one undo step), wheel pitch scroll leaving the rows in
  place, lane-edge resize and its save/reopen, Draw drag sets the length and seeds the next Draw,
  the arrangement Durata box mirrors and seeds the shared length, label-strip drag moves the part.
- Readout text, entry targets and clamping; inline hover readout, double-click entry on one note and
  on a selection, Escape, one undo step; the editor command opens and writes the selected note.
- `CommandChecks` now expects 172 actions.

Not claimed: native GUI launch and gestures, listening, Release and Windows.
