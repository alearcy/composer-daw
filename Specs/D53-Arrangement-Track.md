# D53 — Arrangement track with blocks welded or loose to content

Status: CLOSED 2026-10-30 — user acceptance: "perfetto chiudi task". Extends [D45](D45-Marker-Tracks.md) (sticky header lanes) and [D34](D34-Part-Resize.md) (parts).

## Interview (2026-10-30)

- A lane under the markers holds named, coloured song-form blocks (start/end in beats), drawn and resized in place; saved, undoable.
- Weld is one global switch (default welded). Welded: move/copy carry the parts inside the block, parts crossing an edge are split there; delete removes the content and closes the gap; insert opens space. Only parts and blocks move — tempo, meter and markers stay. Loose: blocks move alone.
- Playlist: block ids in an alternative order (repeats allowed), played without touching the timeline; **Flatten** writes it into the timeline in one undo step.

## Acceptance

- Lane gestures: drag empty space to draw (grid snap, Cmd bypasses), drag to move, Alt-drag to copy, edges to resize (content never follows a resize), double-click to rename, Delete to delete, right-click for colour, duplicate, insert, add to playlist. Header chips: WELD/LOOSE and LIST (playlist menu: append, remove last, clear, play, flatten).
- Blocks never overlap; invalid ranges, blank names, inserts inside a block and missing playlist entries are refused without mutation.
- Eleven registry actions (Commands, assignable keys, Edit menu): show lane, add/insert at playhead (four bars of the meter map), weld toggle, rename, duplicate, delete, add to playlist, clear, play playlist, flatten (confirmed).
- Every operation is one undo step; blocks, weld, playlist and lane visibility survive save/reopen.

- Revision 2026-10-30 (user review): the lane is added from the ruler's right-click menu ("Arrangement" section: show lane ticked, add block), like a marker track; block colours use the shared colour picker.

## Later decisions

Decisions taken during feedback. Where they differ from the text above, they win.

- Global lanes form a band apart from the tracks, with icons and captions. The playlist is edited in a panel docked right (drag to reorder, Delete, "+ Add block", drag a block from the lane; *Show playlist panel*, LIST chip lit while open, close button). Play starts at the first entry and stops after the last.
- Flatten removes the blocks and reports what was written. Block rename is inline (Enter, Escape, Tab/Shift-Tab).
- A "+" on the arrangement and marker headers adds a block / marker; the block "+" appends four bars after the last block, *Insert arrangement block* works at the playhead. The ruler menu has no add entries for these.
- The weld switch is a chain glyph; the lane shows the armed-tool pointer.

## Evidence

[History and evidence](../Evidence/D53-Arrangement-Track.md).
