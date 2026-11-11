# D49 — Minimal inline MIDI editing in the sequencer (notes, velocity)

## Status

Specified 2026-10-30 from the composer interview; implemented 2026-10-30; accepted by the composer 2026-10-30. Builds on [D12](D12-MIDI-Note-Previews.md) (note
previews in parts), [D32](D32-Note-Entry.md) (note entry), [UI07](UI07-Workspace-Chrome.md) (the four
tools), [D46](D46-Multi-Part-Editor.md) (editor parts and selection) and
[D17](D17-Commands-And-Keybindings.md) (registry).

## Requirement (composer interview, 2026-10-30)

1. **Per-track toggle.** Each track has an inline-editing mode, off by default, switched by a
   command and a button in the track header. When on, every MIDI part of the track turns its D12
   preview into editable notes. Off: parts behave exactly as today.
2. **Part vs. notes.** In inline mode the part's label strip keeps part behaviour (move, D34 edge
   resize, context menu, double-click opens the editor); the note area below edits notes.
3. **Operations.** With the existing tools and the same rules as the piano roll: select (click,
   shift-click, lasso within one part), move in time and pitch with grid snap, resize either edge,
   create (Draw/Paint with their D36 lengths), delete (Erase, Delete key). As in the editor, a Draw
   press places the note and dragging before release sets its length (jitter under 3 px keeps the
   proposal, never shorter than one grid step); the committed length becomes the next Draw proposal.
   While any track edits inline, the arrangement tool row shows the Durata seed shared with the
   editor (1/16 to 1 bar); choosing one seeds Draw and Paint. Copy, paste, quantise,
   legato and the other note commands act on the inline selection.
4. **Pitch axis.** One axis per track, fitted to the notes of all its parts (lowest to highest, at
   least one octave, one semitone of margin), so every part of the track shares its rows. Rows are
   whole pixels. Frozen during a gesture; a note dragged past the edge grows the axis by one
   semitone at a time; the axis refits on mouse-up. An empty track shows one octave around C4.
   A plain vertical wheel over an inline part or its header keybed scrolls the track's pitches
   (session-local, kept within 0–127) instead of the arrangement rows; modifier wheels keep D91 zoom.
   Notes scrolled out of the rows are clipped and cannot be hit; they never paint over the lane.
5. **Velocity lane.** A thin lollipop strip at the bottom of each part, shown or hidden per track by
   its own command, only while inline mode is on. As in the editor: grab the nearest dot, its note
   joins or becomes the selection, and the drag moves every selected velocity of the part together.
   Its top edge resizes it (8–200 px, default 24, up grows it); the height is per-track view state.
6. **Shared state with the editor.** If the part is also open in the MIDI editor panel, both show
   the same note selection and every edit at once. One gesture is one undo step in Tracktion
   history, whichever surface made it.
7. **Persistence.** Inline mode and velocity-lane visibility are saved per track as view state:
   not undoable, no schema bump (older files open with both off).
8. **Editor look (amendment, 2026-10-30, from the first GUI review).** Inside the part: black-key
   rows recessed, octave seams, the project grid and bar lines; selected notes in the shared selection
   colour with edge handles; note names when the note is wide and tall enough; the resize cursor over
   either note edge. A 20 px keybed (the style-kit keybed) sits at the right edge of the track header,
   aligned with the track's rows; the header controls give up that width. Its C names sit at the
   bottom of the key, below the black key that would cover a centred name.
9. **Velocity readout and entry (amendment, 2026-10-30), in the inline lanes and the editor's
   velocity lane (D28).** Hovering a dot shows its value in a bubble beside it and in the status bar
   ("Velocity 96 (C4)"); a drag shows the dragged dot's value and the selection's range and change.
   Double-clicking a dot opens a numeric field: the value (1–127) goes to every selected note when
   the dot belongs to the selection, otherwise to that note, which becomes the selection. Enter
   applies in one undo step; Escape or losing focus cancels. Both lane headers show the range
   vertically, 127 at the top and 1 at the bottom (inline: in the keybed column beside the lane).

## Commands

Through the registry, Actions list, Commands search, track context menu and header tooltip, with
assignable keystrokes and live bindings (D17). Both act on the selected tracks, else the focused one;
mixed state turns all on.

| Command | Default | Enabled |
|---|---|---|
| Toggle inline MIDI editing | unassigned | at least one MIDI-capable track selected |
| Toggle inline velocity lane | unassigned | a selected track in inline mode |
| Edit velocity value… | unassigned | selected notes in the editor or an inline part (inline: lane shown) |

## Edge cases

- Folder, FX, bus and master tracks have no toggle.
- Parts too short or tracks too low for a note row of 2 px still edit; notes draw at least 1 px.
- Notes outside the part's visible range (D34 trimmed) are not shown and not editable inline.
- Native text editing (track/part rename) keeps its keys while a text field has focus.

## Acceptance

Automated checks for: the toggle and its save/reopen; mapping between part area and time/pitch with a
frozen axis and refit on mouse-up; move, resize, create, delete and velocity edits as one undo step
each; selection shared with an open editor. GUI gestures, listening and hardware recorded separately.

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
