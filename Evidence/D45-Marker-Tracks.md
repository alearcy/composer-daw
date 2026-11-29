# D45 — Marker tracks with id, colour and name · evidence

[Specification](../Specs/D45-Marker-Tracks.md)

## Follow-up (composer, 2026-10-29)

"Sull'arranger la linea del marker non si vede, si ferma alla traccia marker. Inoltre vorrei un modo
per creare una traccia marker senza dover passare solo dalla lista dei commands."

- Every marker line now crosses the arrangement's track rows over the parts; a range also draws a
  fainter line at its end.
- *Add marker track*, *Add marker at playhead* and *Marker list* are in the Edit menu and in a
  *Markers* section of both rulers' right-click menu (registry entries with live keystrokes).
- The arrangement ruler menu built its row entries from a destroyed temporary; it now keeps the menu
  alive while copying them.
- Automatic: build succeeded; ctest **5/5 passed** (ruler menu and Edit menu checks updated).
  GUI: not yet re-verified.

## Follow-up 2 (composer, 2026-10-29)

"Le tracce marker ... colore deve poter essere cambiato esattamente come le tracce ibride. I marker
possono ereditare il colore della traccia oppure ... scegliere dal color picker. ... spostate su e giu
anche con il trascinamento del mouse ... la traccia tempo deve poter essere ingrandita."

- A marker track has an optional colour of its own (`colour` on its lane entry, undoable), chosen in
  the same picker as track colours (`Arrangement::chooseColour`, now shared by tracks, marker tracks
  and markers); without one it keeps the hue of its position. The header shows the strip and, when
  custom, the D22 wash.
- A marker uses its marker track's colour, or a picker colour of its own; the fixed nine-swatch list
  is gone from the lane menu and the list.
- Dragging a marker-track header up or down moves the lane (accent drop line, one undo step).
- The tempo row and the marker lanes resize from their lower edge in the header column too; before,
  only the lane area took the drag.
- Six registry commands: choose/reset marker track colour, move marker track up/down, choose marker
  colour, use marker track colour (registry count 139).
- Automatic: build succeeded; ctest **5/5 passed** with checks for picker colours, inheritance and
  reset, header-edge resize of both rows and drag reorder with undo. GUI: not yet re-verified.

## Follow-up 3 (composer, 2026-10-30)

"La striscia durante il drag di un marker non si muove ... Non voglio che il tasto destro faccia il
collapse della traccia tempo."

- The arrangement's marker lines draw the lanes' live preview (`MarkerLanes::shown`, `onPreview`
  repaints the timeline), so a line follows its marker during a move or resize. The piano-roll lines
  still update on release.
- Tempo row: a right-click on its header (or on the collapsed strip) opens a menu with *Collapse* or
  *Expand* (registry `collapseTempoTrack`, live keystroke); only a left click on the chevron toggles
  directly.
- Automatic: build succeeded; ctest **5/5 passed** with a check that the drawn markers follow the
  drag before the commit. Not covered automatically: the right-click menu (no event loop in the
  tests). GUI: not yet re-verified.

## Follow-up 4 (composer, 2026-10-30)

1. Marker list: Space plays from the selected marker (locate, then the registry's Play/Stop); while
   playing it stops, as everywhere.
2. Renaming a marker: Tab commits and renames the next marker of the same lane, wrapping to the first
   after the last; Shift-Tab goes back.
3. Right-clicking the empty ruler band above the tempo header opens the ruler menu (timeline rows and
   marker actions).
4. The tempo row and the marker lanes show the arrangement's armed-tool pointer (pencil, brush,
   eraser) over their lane area; headers keep the arrow, resize edges and draggable points their own.
5. Piano roll: markers have their own 16 px *Markers* row under the timeline rows (present while the
   project has markers), so labels never cover bar numbers; ranges are a band along its bottom.
6. A collapsed marker lane keeps every label; point lines are 2 px.

Automatic: build succeeded; ctest **5/5 passed** with checks for Tab renaming and wrap, the collapsed
label, the roll marker row and Space in the list. Offscreen render (not committed) shows the roll row
and a collapsed lane with its label. Not covered automatically: the header-band right-click menu and
the pointer glyphs. GUI: not yet re-verified.

## Evidence

- Code: `Source/MarkerMap.h` (ids, order, previous/next, find), session API and MIDI interchange in
  `ProjectSession`, `Source/MarkerLanes.{h,cpp}` (lanes in the arrangement's sticky header under the
  tempo row), `Source/MarkerList.{h,cpp}` (list window), piano-roll lines and ruler labels in
  `PianoRoll.cpp`, 18 commands in `Commands.h` / `MainCommands.cpp`, `CommandContext::markers`.
- Automatic, 2026-10-29: `rtk cmake --build build-tracktion-matched --parallel 6` succeeded;
  `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` → **5/5 passed**, with
  `Tests/MarkerChecks.h` (arithmetic; add/undo with an auto-created lane; refused ranges, lanes and
  positions; id/name/colour edit and duplicate refusal; id reuse; locked marker keeps its seconds and a
  musical one its beats after a tempo change; lane add/rename/move/delete with undo; loop to range;
  save/reopen of markers, lanes, heights and collapsed state; MIDI export/import of names and beats;
  lane click/drag/move/resize/rename/lock/erase/collapse; commands, navigation and list edits) and the
  registry count now 133. A deliberate failing assertion was caught, so the checks run.
- Offscreen render (not committed) of the window with two lanes, a locked range and the piano roll:
  lanes stack under the tempo row with their colour strips, labels and padlock; the roll shows the
  lines, ruler labels and range band.
- Not verified: GUI launch and native gestures, adding markers during real playback/recording
  (only the code path: no transport stop is called), VoiceOver, listening, hardware, Windows.
