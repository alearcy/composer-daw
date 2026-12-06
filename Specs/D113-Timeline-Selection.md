# D113 — Timeline selection

Status: spec and mockup approved 2026-12-05; implemented 2026-12-06, composer acceptance pending. Mockup:
[Timeline Selection (D113)](https://claude.ai/artifact/MymSN641W82wXUy4i6uFmV). Builds on
[D112](D112-Range-Selection.md) (range selection), [D90](D90-Locators.md) (locators) and
[D53](D53-Arrangement-Track.md) (arrangement track).

The composer selects a stretch of the whole timeline and copies, duplicates, removes or inserts it: music,
markers, form and conductor together. D112 stays the way to act on some tracks only.

## Behaviour

### Selecting

- **Dragging on the arrangement ruler** (any timeline row) selects that time, without moving the playhead or
  interrupting playback. A click (released without dragging) still locates the playhead. The locator band and
  the piano roll ruler are unchanged.
- Over the ruler the pointer is the Range glyph (D112), so the selection can be discovered.
- Within 5 pixels of the playhead the pointer is a hand, and dragging there scrubs the
  playhead as dragging the ruler does today (D04). Elsewhere a drag no longer scrubs.
- Start and end snap to the adaptive grid; Alt frees them; at sample depth they land on samples (D105).
- Shown on the ruler and over every row and global lane with the kit range overlay and a readout. Escape
  cancels the drag, or clears the selection.
- It is selection state, not saved. It replaces a part selection or a D112 range, and they replace it.
- It is independent of loop and punch. *Set loop from selection* and *Set punch from selection* use it.

### What it covers

Every track (hidden ones included), track and plugin automation, tempo, meter, markers, chords, scale changes,
transposition and arrangement blocks. Markers locked to timecode are neither moved, removed nor copied.

### Editing

| Command | Effect |
| --- | --- |
| Copy | Copies everything in the selection. No project change. |
| Cut | Copy, then Delete. |
| Delete | Removes parts, markers, chords and arrangement blocks inside; leaves the gap. Tempo, meter, scale, transposition and automation stay. |
| Cut and close gap / Delete and close gap | Removes the **time**: everything later moves earlier. |
| Duplicate | Inserts the same length right after the selection, with a copy of everything in it, and selects the copy. |
| Paste | **Inserts** the copied length at the playhead: everything later moves, nothing is overwritten. Parts return to their tracks. |
| Split | Cuts every part at both edges. |

- Loop, punch and project locators move with the time that is removed or inserted.
- A block, chord or range marker that straddles inserted time is split around it
  (arrangement blocks never overlap); loop, punch and project ranges stretch.
- Parts crossing an edge are split there; notes crossing it ask the D92 question. Audio edges get the D70 fade.
- A meter change that would fall inside a bar moves to the next bar line.
- Refused, with a message and no history: while recording; with a frozen track (D81); a Paste whose copy comes
  from another project, or from a track that no longer exists.
- Each command is one undo step.

The existing commands, keys and menu entries act on the timeline selection when there is one; no new default keys.

## Out of scope

Selecting on the piano roll ruler, resizing a selection by its edges, several selections, pasting a timeline copy
into another project, a command that inserts empty time.

## Acceptance

Automatic: ruler click locates and drag selects; each command on a project holding every item above, with one
Undo restoring it after the message loop has run; timecode-locked markers stay; refusals leave no history;
D112 still changes only its tracks; full `ctest` passes.

Manual (composer): duplicate and remove a section of a real project, then play across both joins.

## Evidence

[History and evidence](../Evidence/D113-Timeline-Selection.md).
