# D45 — Marker tracks with id, colour and name

## Status

Specified 2026-10-29 from the composer interview; implemented 2026-10-29, awaiting composer acceptance. Builds on [D42](D42-Tempo-Track.md)
(global rows under the arrangement ruler), [D44](D44-Timeline-Rows.md) (position formats) and
[D43](D43-Meter-Track.md) (bar grid).

## Requirement (composer interview, 2026-10-29)

1. **Several marker tracks.** Any number of marker lanes (e.g. "Hits", "Scenes", "Dialogue"), each
   with its own name, added, renamed, reordered and removed. They sit with the tempo row under the
   arrangement ruler and stay there while tracks scroll; each collapses and resizes like the tempo row.
2. **Two marker kinds.** A *point* marker (one position) and a *range* marker (start and end).
3. **Id, name, colour.** Every marker has an id that is unique in the project, assigned at creation
   as the first free positive number and never renumbered on its own. The id can be edited; a
   duplicate is refused. Name defaults to `Marker <id>`; colour defaults to the lane's colour and
   comes from the marker's track: its own picker colour, else the kit hue of its position (see follow-up 2).
4. **Per-marker anchoring.** Each marker is *musical* (keeps its beat when the tempo changes) or
   *locked to timecode* (keeps its time, so a hit stays on its frame). New markers are musical; the
   context menu and the list toggle the lock. A locked marker shows a lock glyph.
5. **Arrangement gestures.** Select tool: click a marker to select it (Shift adds), drag to move,
   drag a range edge to resize, all on the arrangement grid with Alt bypassing the snap. Draw tool, or
   a click on empty lane space with the Select tool: click adds a point marker, drag adds a range.
   Erase tool removes the markers it crosses. Double-click a marker renames it inline (Enter commits,
   Escape cancels, as D20). Escape cancels a gesture. Each gesture is one undo step.
6. **Context menu.** On a marker: Rename, Colour, Lock to timecode (ticked), Set loop to range
   (range markers), Convert to point/range, Delete. On empty lane space: Add marker here. On the lane
   header: Rename lane, Add marker track, Delete marker track, Collapse.
7. **Piano roll.** Markers of every visible lane are thin vertical lines across the grid with their
   id and name in the ruler, ranges as a tinted ruler band. Read-only there; a click on a marker label
   locates to it.
8. **Navigation.** Previous / next marker (all lanes, ranges count by their start); *Go to marker…*
   (type an id or part of a name); *Go to marker 1…9* as nine separate commands.
9. **Add while playing.** *Add marker at playhead* drops a point marker at the current position,
   also during playback and recording, without stopping the transport, into the selected marker lane
   (else the first, creating one if none exists). Each press is its own undo step.
10. **Marker list window.** A table of every marker: id, name, lane, kind, start, end (ranges),
    anchor and colour. Start and end use the transport's primary format (D44). Id, name, start and end
    edit inline on a double-click; lane, kind, anchor and colour open a menu on a click; the first
    column (▶) or Return locates there; Delete removes the selected rows. Its selection is the
    lanes' selection, and it reflects edits from the lanes live and vice versa.
11. **MIDI interchange.** Export writes every marker as an SMF Marker meta event (`FF 06`) at its
    beat, ranges as a Marker at the start and a Cue point (`FF 07`) at the end. Import reads Marker
    and Cue meta events into a new marker track named after the file, as point markers.
12. **Saved with the project.** Lanes, markers, lane heights and collapsed state reopen with the
    document.

## Commands (category Markers, no default keystroke, reassignable, Actions list and Commands search)

`addMarkerAtPlayhead`, `previousMarker`, `nextMarker`, `goToMarker` ("Go to marker…"),
`goToMarker1` … `goToMarker9`, `addMarkerTrack`, `showMarkerList` ("Marker list"),
`renameMarker`, `toggleMarkerLock`, `setLoopToMarkerRange`. `Delete selection` deletes selected
markers while a marker lane or the list has focus. None act while a text field has focus.

## Design decisions

- **Tracktion owns the model.** Markers are `MarkerClip`s on the edit's marker track: the clip
  carries `markerID`, name and position, and its sync type (`syncBarsBeats` / `syncAbsolute`) is
  exactly the musical/timecode anchor — `EditTimecodeRemapperSnapshot` already skips absolute clips
  when the tempo changes. The edit's undo manager covers every change and the edit file saves them:
  no `.composer` schema bump.
- **One Tracktion marker track, lanes as a property.** Tracktion creates and finds exactly one
  `MarkerTrack` (`Edit::ensureMarkerTrack`, `getMarkerTrack`, `MarkerManager`) and fixes its name, so
  the composer's lanes are a `COMPOSERMARKERLANES` list on the edit root and each clip carries
  `composerLane`, `composerPoint` and an optional `composerColour`. A file whose markers have no lane
  of this document (made elsewhere) moves them to the first lane on open, like the D29 master
  migration, and stays modified.
- **Point markers** are clips flagged as points with a nominal one-beat length that is never drawn or
  edited: Tracktion removes zero-length clips when it loads an edit.
- **Loop to range** remembers the marker: the session re-applies the loop on every play, and a range
  marker wins over the selected part until another part is selected.
- **Lane view state** (height 40–240 px, default 40, collapsed) follows the tempo row: document view
  state, no undo step, no dirty flag.
- **Pure arithmetic** for id allocation, ordering and previous/next lives in a small header with unit
  checks, like `MeterMap.h` and `TempoMap.h`.

## Acceptance

- Unit: first-free id allocation, duplicate id refused, previous/next order across lanes and ranges,
  locked marker keeps its seconds and a musical one its beat after a tempo change.
- Click and drag in a lane add a point and a range; one undo each. Move, resize, rename, recolour,
  lock and delete work from the lane, the context menu and the list.
- Add marker at playhead during playback adds markers without stopping the transport.
- Commands appear in the Actions list and Commands search and accept a keystroke.
- MIDI export/import round-trips marker names and beats.
- Save/reopen keeps lanes, markers, ids, colours, anchors, heights and collapsed state.

## Out of scope

Arranger/section track behaviour (D53), marker-driven cycle playlists, video and cue sheets,
editing markers from the piano roll, markers per part.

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
