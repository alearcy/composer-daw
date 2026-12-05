# D112 — Range selection in the arrangement

Status: spec and mockup approved 2026-12-04; implemented, awaiting CI and the composer's manual checks. Mockup:
[Range Selection (D112)](https://claude.ai/artifact/55M3QaNcCScFYE5vXdboAP). Extends D92
(Scissors, Split at playhead), D46 (part marquee), D16 (part copy and paste), D53 (arrangement ripple),
D73 (transients) and D105 (sample snap).

The composer selects a stretch of time inside one or more parts and copies, cuts, duplicates or deletes just
that stretch, without splitting by hand first.

## Behaviour

### The range

- A range is one start and one end shared by a run of **contiguous tracks**, gaps included. It covers MIDI and
  audio parts. There is one range at a time; it is selection state, not saved in the project.
- Making a range clears the part selection; selecting a part clears the range.
- Three ways to make one, all by dragging:
  1. the **Range tool**, a new arrangement editing tool;
  2. **Select with part zones** (a setting, off by default): the upper half of a part makes a range, the lower
     half moves the part, and the pointer shows which;
  3. **Ctrl+drag** with Select. Ctrl+click no longer opens the context menu on the arrangement timeline; the
     right button does. On a part's edge bands Control keeps the D71 stretch, so a Ctrl+drag range starts
     anywhere else.
- In every gesture a part's edge bands and fade handles keep their trim, stretch and fade gestures.
- Start and end snap to the adaptive grid; Alt frees them; at sample depth they land on samples (D105).
- Drawn with the kit range overlay and a readout. Escape cancels the drag, or clears the range.

### The cursor

- A click without a drag, with any of the three gestures, places a **cursor**: a single line on one track, a
  range of zero length.
- **Tab** moves it forward to the next target, **Shift+Tab** back. **Option+Tab** extends the range forward to
  the next target, **Option+Shift+Tab** backward.
- The target has two modes, switched by a command and by a dropdown beside the tools:
  - **Zero crossing**: the next zero crossing of the audio under the cursor.
  - **Transient**: the next transient or part edge, moved to the nearest zero crossing.
- On several tracks the first track of the range gives the targets. Where there is no audio (MIDI part or gap)
  both modes go to the next note start, note end or part edge.
- Tab keeps its current meaning in text fields and renames.

### Editing

Parts crossing a range edge are split there by the operation, not by making the range. Pieces keep what D92
gives them; audio edges get the D70 anti-click fade. Notes crossing an edge ask the D92 question (Split notes /
Keep notes whole / Cancel). Track automation follows the content as it does for parts today.

| Command | Effect |
| --- | --- |
| Copy | Copies the range content, keeping offsets and track order. No project change. |
| Cut | Copy, then Delete. |
| Delete | Removes the content and leaves the gap. |
| Cut and close gap / Delete and close gap | Removes the **time** from the whole project. |
| Duplicate | **Inserts** the range length of time into the whole project right after the range, puts the copy of the range tracks there and selects it. |
| Paste | At the playhead, from the selected track downward; replaces what it covers, moves nothing. |
| Split (Cmd+T) | With a range, cuts at both edges; with a cursor, cuts there. |

- **Whole-project time** (close gap, Duplicate): every track (not only the range tracks), automation, tempo,
  meter, markers, chords, transposition, arrangement blocks and locators move together. Markers locked to
  timecode stay. A meter change that would fall inside a bar moves to the next bar line.
- Closing a gap is how split pieces are joined again: after Delete the range stays, so Delete and close gap
  closes it. No glue or render is involved; Glue (D79) is unchanged.
- Paste is refused, with a message, when the copy needs more tracks than exist below the selected one.
- Each command is one undo step; a cancelled or refused one leaves no history.

### Commands

Range tool, Tab target mode, next / previous target, extend forward / backward, Delete and close gap and Cut and
close gap go in the registry (Actions, Commands search, assignable keys, Edit menu). Cut, Copy, Paste,
Duplicate, Delete and Split reuse the existing commands, which act on the range when there is one.

Default keys: Range tool **X**, Delete and close gap **Option+Backspace**, Cut and close
gap **Cmd+Option+X**, target mode switch unassigned.

## Out of scope

Ranges in the piano roll, non-contiguous tracks, several ranges, dragging a range to move or copy it, Paste that
inserts time.

## Acceptance

Automatic: each gesture makes the same range; a cursor and both Tab modes land on the expected samples of a
known file; Copy, Cut, Delete, Paste on MIDI, audio and mixed multi-track ranges, one undo restores; close gap
and Duplicate shift every item listed above and keep timecode-locked markers; refused paste leaves no history;
commands registered; full `ctest` passes.

Manual (composer): the three gestures, Tab through audio, and cut edges sound click-free.

## Evidence

[History and evidence](../Evidence/D112-Range-Selection.md).
