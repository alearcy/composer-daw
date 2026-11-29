# D66 — MIDI takes: merge, replace, new take, comping by selection

Status: spec approved by the user 2026-11-09 ("approvo"). Mockup
[D66 MIDI Takes](https://claude.ai/artifact/MejdhG6f5oSe41wUHmx1EW) approved by the user 2026-11-09 ("approvo").

## Purpose and predecessors

Choose what a MIDI recording does to existing material, keep alternative performances as takes, and
assemble the best one by selecting ranges. Extends [D15](D15-MIDI-Recording.md) (recording, merge into
parts, live preview), [D19](D19-Track-Controls.md) (arm/record target), [D90](D90-Locators.md) (punch)
and [D65](D65-Retrospective-Record.md) (Capture MIDI, whose provisional merge and loop rules are
replaced here). Audio takes remain [D76](../TASKS.md).

## Interview — 2026-11-09

- Modes: **Merge** (today's overdub), **Replace**, **New take**. A global mode plus a per-track mode;
  a track left on **Global** follows the global mode, otherwise its own mode wins.
- Loop: each pass follows the mode. Merge sums the passes, Replace keeps the last pass, New take makes
  one take per pass.
- New take without loop: the take goes into the overlapping part, which grows if needed; on empty space a
  new part with one take. A take crossing several parts joins them into one part first.
- Takes are shown as take lanes under the track, opened only with a header chip ("T n"), never
  automatically. Selecting a range on a lane makes that take play there (comping by selection).
- The piano roll shows and edits the comp; an edit writes into the take the note comes from, so
  re-comping never loses it. A drawn note goes into the take active at its attack.
- At a comp boundary the attack decides: a note plays when its attack lies in its take's section, with its
  full length. Nothing is truncated.
- Take actions: Use whole take, Delete take, Flatten comp, Take to new track.
- Capture MIDI follows the active mode.

## Behaviour

### Record mode

- Effective mode of a recording = the record target's mode, or the global mode when the track is on
  Global. Only one track records at a time (D15), so there is never a conflict.
- Global mode: Merge by default; saved with the project, undoable. Per-track mode: Global by default,
  saved with the track, undoable. Changing either during a take is refused (as arm, D19).
- **Merge**: as D15 today: notes join the overlapping part or a new part. Loop: passes are summed.
- **Replace**: material previously inside the recorded range is removed: notes whose attack lies in it and
  controller events inside it; parts stay. Recorded range = take start to Stop, the punch range with punch
  on (D90), the loop range in loop recording, where only the last pass is kept. A pass that captured
  nothing removes nothing.
- **New take**: the recording becomes a new take of the part under it (a part touched by the recorded
  range; several touched parts are first joined into one, their content and gaps becoming take 1).
  The part grows to cover the recorded range; older takes are empty in the grown span. On empty space a
  new part with a single take is created, which behaves as a normal part. Loop: one take per pass that
  captured a note or controller, in one part covering the loop range.
- A newly recorded take becomes active over its recorded range; the rest of the comp is unchanged.
- In a part that already has takes, Merge and Replace act on the comp: each new note goes into the take
  active at its attack; Replace removes from the takes active in the range.
- Each recording, including joining, take creation and comp update, is one undo step ("Record MIDI").
- Capture MIDI (D65) uses the same rules with its phrase as the recorded range and "Capture MIDI" as the
  step name; with loop on it still captures the last pass, so New take adds one take.

### Takes and comp

- A part with two or more takes plays its comp: a sequence of sections, each a beat range assigned to one
  take. Notes play when their attack is in a section of their own take, with their full length;
  controller events play when they lie in their take's section.
- Take lanes: the track header chip "T n" (n = most takes in any part of the track; hidden at n < 2)
  shows or hides one lane per take index under the track. Lane i shows take i of each part, the active
  sections at full strength and the rest dimmed. Visibility is view state saved with the project, not an
  undo step.
- **Comp by selection**: a Select drag on a take lane, snapped to the grid, makes that take active over
  the dragged range inside the part. One undo step "Comp take".
- **Use whole take**: click on a lane's header, or the command: that take is active over the whole part.
- **Delete take**: removes the take; its sections pass to the previous take (the next one when deleting
  take 1). When one take remains the part becomes a normal part and its lanes go.
- **Flatten comp**: the comp becomes the part's only sequence; the other takes are removed.
- **Take to new track**: copies the take, as a normal part at the same position, to a new hybrid track
  created below the owner as Quick track creation does (no instrument copied).
- Editing: the piano roll, inline editing (D49) and the multi-part editor (D46) show the comp. Moving,
  resizing, deleting or changing a note edits it in its source take; a note moved so its attack leaves its
  take's section moves into the take active at its new attack. Drawn and pasted notes go into the take
  active at their attack. Controller lanes follow the same rule per event.
- Part operations keep takes: move, copy/duplicate, resize (D34), note-driven growth (D37), split
  (D92: every take and the comp are split), glue/join (takes are kept per index, comp sections kept),
  delete. Articulation directions (D63) and region automation (D61.2) stay on the part, not the takes.

## Commands

All in the shared registry, Actions list, Commands search, assignable keys (unassigned by default),
live bindings in menus and tooltips:

- Record mode: Merge / Replace / New take (global; ticked in its menu).
- Track record mode: Global / Merge / Replace / New take (record target, else selected track).
- Show/hide take lanes (selected track).
- Use whole take, Delete take, Flatten comp, Take to new track (take under the pointer or the selected
  lane; part's takes context menu too).

## UI

Approved mockup: [D66 MIDI Takes](https://claude.ai/artifact/MejdhG6f5oSe41wUHmx1EW), boards "D66 · Takes in the
arrangement" and "D66 · Comp gesture, menus and states" (approved 2026-11-09). Recorded in `UI/DESIGN.md`.

## Architecture

- Takes are Tracktion `MidiClip` takes (the clip's take sequences, saved in the clip state, under
  Tracktion history). Tracktion's `MidiCompManager` truncates notes at section edges, so Composer owns
  the comp: sections stored as a Composer child of the clip state; the playing sequence is a comp list
  rendered from the takes by the attack rule, each rendered note carrying its source take note identity
  so edits are redirected and the comp re-rendered in the same transaction.
- Recording keeps Tracktion's capture (D15). Modes are applied at commit on the message thread, extending
  the existing punch snapshot (`notesBeforeTake`/`partsBeforeTake`, `applyPunch`), and `MidiInputDevice`
  merge settings; no audio-callback work.
- Record modes: global in the edit state, per-track on the track state. Schema 3 (the shared D61–D66
  bump; no new version). Projects without the new properties open as Global/Merge without takes.
- Save stays atomic; reopen restores takes, comp, modes and lane visibility.

## Acceptance

1. Global Merge, track Global: recording behaves as D15 (overdub), in and out of loop (passes summed).
2. Track set to New take with global Merge: New take wins; back to Global: Merge applies.
3. Replace without loop removes old notes only inside the recorded range; with punch only inside punch;
   in loop the last pass replaces the loop range.
4. New take over a part adds take 2 active over the recorded range; over two parts joins them; on empty
   space creates a normal part; in loop one take per non-empty pass.
5. "T n" shows/hides lanes; dragging on a lane comps that range; boundary notes follow their attack and
   keep their length; Use whole take, Delete take, Flatten comp, Take to new track work, each one undo step.
6. Editing a comp note in the roll changes its source take; re-comping keeps the edit; a drawn note lands
   in the active take.
7. Split, resize, duplicate and move keep takes and comp. Capture MIDI follows the mode.
8. Undo/redo per step; save/reopen keeps takes, comp, modes and lane visibility; an older project opens
   unchanged.
9. Commands in Actions/Commands search with assignable keys; menus/tooltips show live bindings.
10. Real-component snapshots compared with the approved board.

Proof: pure comp/take logic checks, native software-MIDI regression in `TransportTests` for the three
modes with and without loop/punch (as D15/D65), command/registry checks, build and full CTest. GUI
gestures, listening and physical keyboard timing remain separate user evidence.

## Addition: take lane height, take names, editing a take — 2026-11-09

Status: interview done 2026-11-09; spec and board "D66 · Lane height, names and editing a take" of
[D66 MIDI Takes](https://claude.ai/artifact/MejdhG6f5oSe41wUHmx1EW) approved by the user 2026-11-09 ("approvo"). Implemented;
evidence below.

Interview:

- Each take lane has its own height, set like a track's: drag its lower edge, or use the height presets.
- A take can be renamed. The name belongs to the lane: lane n names take n of every part of the track.
- While renaming, Tab follows the row order: track name, then its take lanes when they are open, then the next
  track; Shift-Tab goes back.
- Double-clicking a part on a take lane opens that take in the MIDI editor. The comp is unchanged: the editor
  shows every note of the take, dims those the comp does not play, and edits write into the take.

### Height

- A take lane defaults to 40 px and ranges over the track limits (24–320 px, 4 px steps). Dragging the seam under
  the lane resizes it, with the track resize cursor and live preview. One undo step, "Resize take lane".
- The Track Height commands (Micro … Jumbo, Increase, Decrease) act on the focused take lane while a lane header is
  focused (pressed or tabbed to last; selecting a track or part ends it), otherwise on the selected track, as today.
- Saved with the track; reopen restores it.

### Name

- Default "Take n". Rename by double-clicking the name in the lane header, by the lane ▾ menu "Rename…", or with
  the new command **Rename Take**. Enter commits, Escape cancels. A blank name restores "Take n". One undo step,
  "Rename take".
- The name appears in the lane header, in the part's Takes submenu entries, in comp captions on the part, and as the
  new track's name with Take to new track ("Strings Hi Legato pass").
- Tab/Shift-Tab in the name field commit and move along the row order: track name → take lanes (open lanes only) →
  next track. The editor field gets the same description as the track one.
- Deleting a take from its lane (every part of the track) removes the lane's name and height and moves the later
  lanes up, so each name stays with its take. Deleting it from a single part's menu leaves the names. When a track
  ends with fewer than two takes, its lane names and heights are cleared.

### Editing a take in the MIDI editor

- Double-click on a part's section of a take lane, or the new command **Edit Take** (focused lane; the part under the
  last press, else the selected part of that track holding the take, else its first such part): the part becomes the
  only part in the editor, which shows take n.
- The editor lists every note and controller event of the take. Notes the comp plays are painted as usual; the rest
  are painted at 35 % (selected ones keep the oxblood fill at 50 %), and do not sound in playback. Note preview on
  click still sounds. A 3 px accent strip under the ruler marks the ranges where the comp plays the take.
- Every edit writes into the take: moving, resizing, transposing, velocity, splitting, deleting, drawing, pasting,
  controller lanes. The comp is never changed; a note whose attack moves into or out of the take's sections starts or
  stops playing. Each gesture is one undo step with its usual name.
- Parts column: the part row's second line reads "Take n · <name>" in accent instead of the track name. The editor
  returns to the comp when the part (or any other) is selected or opened from the track row, or when the take is
  deleted or flattened away.
- Part growth (D37) works as in the comp: comp sections and every take move with the content.
- Inline editing on the track (D49) keeps showing and editing the comp.

### Commands

Rename Take, Edit Take (Track category, unassigned, available with a focused take lane). Track Height commands
gain the focused-lane target. Menus show live bindings: the lane ▾ menu adds "Rename…" and "Edit in editor"; the
part's Takes submenu adds "Edit take ▸".

### Storage

Track child `COMPOSER_TAKE_LANES` with `LANE` children in take order (`name` when renamed, `height` when not
40). Schema 3 unchanged; projects without it open with defaults.

### Acceptance

11. Dragging a lane seam and the height commands resize only that lane; undo/redo and save/reopen keep it.
12. Renaming via double-click, menu and command; blank restores the default; Tab/Shift-Tab follow the row order
    through open lanes; names survive save/reopen, Delete take from a lane shifts later names.
13. Double-click on a take lane part opens the take: all its notes listed, out-of-comp notes dimmed; editing,
    drawing, deleting and controller edits change only that take, the comp's sections stay, playback follows the
    attack rule; undo restores; selecting the part on the track returns the editor to the comp.
14. Real-component snapshots compared with the addition board.

## Addition: dragging a comp cut — 2026-11-09

Interview (user, 2026-11-09): where a comp switches from one take to another, the cut can be dragged on the take lanes
to narrow one take's section and widen the other's. Answers: the cut stops at the neighbouring cut (the narrowed
section keeps at least one grid step, so no section disappears by dragging); it is grabbed only on the take lanes, on
the edge of the highlighted range in either of the two lanes involved, with the ↔ cursor and an accent edge; the part on
the track keeps its dashed edges only. The user approved this description as the design ("Si ferma al taglio vicino",
"Solo nelle take lane"); no separate board.

- With Select, hovering within 4 px of a cut on a lane whose take starts or ends there shows the ↔ cursor and a 2-pixel
  `accent` edge on both lanes involved. Dragging previews the bands, note brightness and the part's dashed edges live,
  with an `accent` chip "Cut 3.3.000"; release moves the cut, one undo step "Move comp cut". Snapped to the grid, Alt
  free (one tick minimum); clamped between the neighbouring cuts or the part's edges. Escape cancels.
- Session: `compBoundaries(part)` and `moveCompBoundary(part, from, to)`, refused outside the neighbours.

Checks: `ProjectSessionTests --takes` — the cuts of a part, moving one (notes change take by their attack), refusals past
a neighbour or the part start, undo; UI: hover cursor, drag on one lane (snapped), drag on the other lane clamped before
the part's end, one undo step per drag ([render](Assets/D66/arrangement-comp-cut-drag.png)). Build, CTest 9/9.

## Typography: the system font — 2026-11-09

The app rendered JUCE's macOS default sans (Lucida Grande), not the system font `UI/DESIGN.md` names. With the user's
approval the kit's look and feel now resolves every default sans font to the system UI typeface (SF Pro on macOS),
bold as its 700 weight (the system font is variable; JUCE 9 clones the weight), and `MainComponent` makes it JUCE's
default look and feel so every font, menus and dialogs included, uses it. Kit check: the sans is the system typeface,
bold has visibly more ink. Side effect worth a look in the app: any JUCE-drawn window without its own look and feel now
takes the kit's (plugin editors themselves are untouched). Not verified: a full visual pass of the app with the new
font.

## Later decisions

Decisions taken during feedback. Where they differ from the text above, they win.

- While a Replace or New take records, the material it replaces is muted until Stop (not with punch). The T chip shows at the default track height.

## Evidence

[History and evidence](../Evidence/D66-MIDI-Takes.md).
