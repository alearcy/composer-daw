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

## Later decisions

Decisions taken during feedback. Where they differ from the text above, they win.

- Marker lines cross the arrangement's track rows and pinned rows, and follow a marker while it is dragged.
- *Add marker track*, *Add marker at playhead* and *Marker list* are in the Edit menu and both rulers' right-click menu.
- Marker tracks have an optional colour and markers inherit it or have their own, chosen in the shared colour picker (no swatch list). Marker-track headers drag to reorder; the tempo row and marker lanes resize from their lower edge in the header too.
- A right-click on the tempo header opens *Collapse* / *Expand*; only the chevron toggles directly. A right-click on the empty ruler band opens the ruler menu.
- Marker list: Space plays from the selected marker. Renaming: Tab / Shift-Tab move to the next / previous marker of the lane.
- The tempo row and marker lanes show the armed-tool pointer. The piano roll has its own 16-px Markers row. A collapsed marker lane keeps its labels.

## Evidence

[History and evidence](../Evidence/D45-Marker-Tracks.md).
