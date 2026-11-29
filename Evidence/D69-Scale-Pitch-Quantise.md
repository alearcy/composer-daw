# D69 — Scale-constrained pitch quantisation · evidence

[Specification](../Specs/D69-Scale-Pitch-Quantise.md)

## Implementation

- Pure mapping `chord::toScale` in `Source/ChordNotes.h`; session `ProjectSession::quantisePitchToScale`
  in `Source/ProjectSessionChords.cpp` (`setNoteNumber` under one transaction). Command
  `command::quantisePitchToScale` (`MainCommands.cpp`), flow in `MainComponent::quantisePitchToScale`,
  part-menu action 8 in `Arrangement::partMenu`; note menu `PianoRoll::popupNoteMenu` → `onNoteMenu` →
  `MainComponent::showNoteContextMenu`.

## Evidence (2026-11-12)

- `cmake --build build-tracktion-matched -j8`: app and tests build.
- `ctest` in `build-tracktion-matched`: 13/13 passed. `Chords` (`scaleQuantise`) covers every key and
  mode landing on the scale, in-scale notes untouched, ties downward, the harmonic-minor augmented
  second and the 0/127 edges; `ChordLane` (`ChordChecks::pitchToScale`) covers the per-note scale across
  a scale change, only pitch changing, the named undo step and its restore, the refusals, the registry
  entry, the command on a selected part, and the note menu (right-click on empty grid with no selection
  opens nothing; on a note it selects that note and opens the menu; the command then acts on it alone). `CommandChecks` count is 408; the part-menu check lists the
  new entry.
- GUI (composer, 2026-11-12): the note menu in the piano roll and the command; reported working by the user.
  A separate listening check is not recorded.
