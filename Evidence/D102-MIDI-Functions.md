# D102 — MIDI functions drawer: Quantize, Humanize, Transpose, Note operator · evidence

[Specification](../Specs/D102-MIDI-Functions.md)

## Implementation

- Pure functions `Source/MidiFunctions.h` (`composer::midifn`): `quantize` (swung nearest line per bar,
  window, dead zone, Keep · End · Fixed), `humanize` / `humanizePoints` with seeded `randoms`,
  `transpose` (chromatic, `byDegrees` in scale), `split` / `slots` (geometric curve, grid, gate, ramp).
- Session `Source/ProjectSessionMidiFunctions.cpp`: `runMidiFunction` (one named step),
  `previewMidiFunction` (an `Edit::UndoTransactionInhibitor` holds one transaction; each recompute is
  `undoCurrentTransactionOnly` + rewrite, which also restores the redo history), `applyMidiPreview`,
  `cancelMidiPreview` (never undoes when another edit took over the history), settings as an
  application property. Recording and a document change end the preview.
- Drawer `Source/MidiFunctionsDrawer.h/.cpp`; kit `style::GlyphToggle`, `Icon::triplet`, `Icon::dotted`.
- `MainComponent`: layout, scope and readout, `Commands::onBeforePerform` and a press watcher ending the
  preview, roll keys ending it (`PianoRoll::onUserKey`), eleven commands, the note menu and the part menu.

## Evidence (2026-11-13)

- `cmake --build build-tracktion-matched -j8`; `ctest` 15/15 in `build-tracktion-matched`, 1/1 in
  `build-style-kit` (glyph toggle and the two glyphs).
- `MidiFunctions` (pure): strength, triplet and dotted grids, full swing, window, dead zone, end and
  fixed lengths, the collapsed end, bar restarts in 3/4, the part floor; humanize seeds, chord lock,
  clamps, zero amounts, points in range; transpose chromatic, range refusal, degrees per scale, octaves;
  note operator equal, ±curve ratios, gate, velocity ramp and clamp, triplet grid, tiny notes, tick limit.
- `MidiFunctionsSession` (`session`, `ui`): one named step; refusals; preview recomputed from originals;
  cancel with no history and the redo kept; apply; a failing recompute keeping the originals; a function
  switch; a foreign edit never undone; transpose across a scale change; repeats produced and undone; part
  growth; humanize preview stable per seed, chord together, velocity range, CC limited to the
  selection's range, pitch bend untouched; settings JSON round trip and clamping; the eleven registry
  entries; the drawer layout and readout; a drawer change previewing; another command, a press outside
  cancelling and a press inside keeping it; Apply as one step; direct commands; transpose steps;
  collapse and expand with the setting kept. Part-menu check updated with the four entries.

GUI check in the running Debug app (2026-11-13, a new empty session, mouse and keys): the drawer at the
editor's left edge with its target readout ("Nothing to process", "1 note · 1 part", "3 notes · 1 part",
"All notes of 1 part"); a Strength step started a Quantize preview (PREVIEW badge, Apply lit, Cancel
shown, status "Quantize preview: 2 changes"); Cancel restored the notes; Apply committed ("Quantize
applied."); Note operator Count 6 / Curve +5 / Gate 98 % recomputed live from the originals (6 repeats
per note, the selection following the repeats) and applied; Transpose +2 previewed on all notes of the
part and Escape cancelled it ("Preview cancelled."); the collapse chevron folded the drawer to the
MIDI FUNCTIONS rail and the rail's chevron opened it again. Found and fixed: a section header's chevron
kept its old state after a click until the next refresh (`Body::toggle` now refreshes; checked in
`MidiFunctionChecks::ui`). Startup took about two minutes because the saved Audient EVO16 was absent and
ARC X loaded in Monitor FX — unrelated to this task.

Humanize in the running app (same session): Random started a preview ("Humanize preview: 18 changes",
velocity stems varying, the repeats' timing spread), Velocity ± 16 widened it from the same offsets, and
Apply committed it. The ⌃⌥-drag strum gesture (D06.3) could not be driven live: the automation tool does not carry ⌃⌥
through a drag into the window; its automatic checks stand. The drawer's Strum section (addition,
approved 2026-11-13): `midifn::strum` over `chord::strumStarts`, checked in `MidiFunctionsTests`
(`strumChecks`: up, down, ends kept, lone notes, chords per part, zero ms, the one-tick floor) and in
`MidiFunctionChecks::session` (30 ms at 120 bpm, one *Strum* step, "No chord to strum."); registry and
part-menu checks include it (CommandChecks count 433).

Strum section in the running app (new build, 2026-11-13): on a three-note chord, Per note 150 ms
previewed an up-strum low to high with the ends kept ("Strum preview: 2 changes"); Down re-ordered it
high to low from the originals; Apply committed it ("Strum applied."). The section chevrons now follow
their clicks (the fix above, seen live).

Not claimed: listening, Release and Windows.

Evidence (2026-11-13, Scale quantize and Cancel restore): `cmake --build build-tracktion-matched -j8`
and `build-style-kit` build; `ctest` 15/15 and 1/1 passed. `Chords` covers Up and Down and the 0/127
edges; `MidiFunctionsSession` covers the Scale quantize preview, Cancel, the *Quantise pitch to scale*
step and its refusal, the section and its readout, and Cancel (button, another command, a press
elsewhere) restoring Strength in the drawer and in the saved setting. Snapshots regenerated
(`midi-functions-sections.png`, `piano-roll-harmony.png`). Not checked in the running app.
