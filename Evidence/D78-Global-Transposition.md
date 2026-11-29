# D78 — Global transposition track · evidence

[Specification](../Specs/D78-Global-Transposition.md)

## Implementation (2026-11-19)

- Model `Source/Transposition.h` (events, `offsetAt`, sounding scale and chord, the audio pitch curve, the
  playback snapshot, `HeldNotes` and `apply`); session `Source/ProjectSessionTransposition.cpp` (events in
  `COMPOSERTRANSPOSE` on the edit state, Follow as `composerTransposeExcluded` on a track or folder definition,
  `refreshTransposition` publishes per track through `handoff::Registry` with `refreshChordPlayback`, `pitchCurveOf`,
  the take written at played − offset).
- Playback: `ComposerTranspositionNode` (`Source/TranspositionNode.h`), inserted by `cmake/TracktionMidiSafety.cmake`
  after the Play via node and before the chase node, gate and plugins, so parts, Play via chords, auditions and live
  input all pass it; the node never allocates or locks; held notes keep the pitch they started at across graph
  rebuilds.
- Audio: `audioQuantise::Plan::pitch` (copy seconds → semitones) joins the plan and the copy's name; the renderer cuts
  each block at a change and sets Signalsmith's transposition; Tape plays its speed as pitch plus the offset; attack
  splices are dropped where the offset is not 0. A part plays its untransposed copy until the new one is ready (D75).
- UI: `Source/TransposeLane.*` (lane, call-out, menus), the roll's Transpose row (`PianoRoll.cpp`), the chord lane's sounding names,
  the header mark, the track and folder menus, the strip's checkbox, commands in `MainCommands.cpp`.

### Limits

- A locate (or play start) inside a note that crosses a change re-sends the note at the offset where playback starts,
  as Tracktion re-sends it there; from its own start it plays at its start's offset.
- A looped audio part plays at the offset of its start throughout; an ARA part does not follow (its plugin owns the
  audio). Step input writes the keys pressed (not played − offset).

### Evidence (2026-11-19)

- `ProjectSessionTests --transposition` (ctest `TranspositionSession`): pass — model (offset lookup, sounding scale and
  chord, `HeldNotes` by source, drops outside 0–127), session (add/replace/move/remove/reset/nudge, each one undo step,
  ±12 clamp, tempo change keeps bar and beat, Follow on tracks and folders, the published snapshots, notes out of
  range by range, a take written at played − offset with one note dropped and counted, save/reopen of events, Follow
  and view state, damaged values, older files), the chord lane's sounding names and scale row with unchanged
  numerals, the lane's gestures (Draw, drag one undo step, double-click call-out, copy/paste, Erase, collapse), the
  ten registry commands (descriptions, no default keys), the track menu's ticked entry and the roll's Transpose row
  (toggled from the registry, grid pushed down by its height, saved with the document).
- `TransportTests --transposition` (ctest `TranspositionPlayback`): pass — through the track graph a note keeps its
  start's offset to its note off (60 across the change at beat 2 on and off as 60), +3 and −2 sound to the sample
  (offs within Tracktion's usual 4 samples), 126 + 3 neither starts nor stops, a held note released at its started
  pitch after its event changed, an excluded track plays as written, a reset reaches the running graph, nothing written
  changes. Renderer: +3 on a 440 Hz tone 525.0 Hz (zero-crossing estimate; 523.3 expected, within 1 %) in Polyphonic,
  Rhythmic and Light at the same length; a change at 1 s 438.5 Hz then 524.2 Hz; Tape 200 % +3 261.4 Hz (261.6
  expected) at twice the length; through the session an audio part +3 525.0 Hz ending at 2.0 s, and 440 Hz when its
  track is excluded.
- Full `ctest` in `build-tracktion-matched`: 48/48 passed (CommandChecks' registry count 510 and the Edit menu's
  documented list updated).
- Real-component snapshots `UI/Library/snapshots/transpose-lane.png`, `transpose-editor.png`, `piano-roll-transpose.png` (the revised
  row)
  compared with boards 1–2: as drawn, except sounding keys spelled "Eb" (the chord lane's existing spelling, not "E♭")
  and the mockup's explanatory footer lines, which are not UI. The header mark and track menu (boards 1, 4) are
  covered by the session checks, not by a snapshot.
- GUI and listening: accepted by the composer 2026-11-19 (everything at the first check except the badge, then the
  revised Transpose row).
