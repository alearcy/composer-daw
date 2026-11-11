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

## Implementation and evidence — 2026-11-09

Resolved differences from the approved text and boards:

- Architecture: the takes are not Tracktion `MidiClip` takes. The part's own sequence holds what the comp plays;
  the material of each take that the comp does not play is parked under a `COMPOSER_TAKES` child of the clip state
  (`TAKE` children, then `SECTION` children with start beat and take index). A playing note belongs to the take
  whose section holds its attack, so every existing editor (roll, inline, multi-part, controller lanes) edits the
  take that plays there with no redirection, and re-comping only moves events. Tracktion's own takes are used only
  transiently: Replace and New take record with the input's `mergeRecordings`/`replaceExistingClips` off, so
  Tracktion leaves a new part with one take per loop pass, which Stop places and removes.
- Track record mode commands act on the selected track (the menus select the clicked track first), not on the
  armed one: a menu choice must change the track it was opened on.
- The REC caption sits at the end of the name line of two-line headers (70 px and taller), not on its own line;
  compact headers show it nowhere (the inspector row and the track menu still do).
- The T chip is 30 px and appears only in two-line or wide headers; at the 260 px column it takes the room of the
  inline-editing glyph, which then lives in the overflow menu (the existing narrow-column fallback).
- Take lanes are a fixed 40 px (no seam resize); the board's resize note is not implemented.
- Commands are in Actions/Commands search: Record mode ×3 (Transport), Track record mode ×4, Show take lanes,
  Takes: Use whole take / Delete take / Take to new track / Flatten comp (Track), all unassigned by default. The
  take actions act on the take lane pressed last; Flatten also on the selected parts with takes.

Implementation:

- `Source/MidiTakes.h`: the comp step function (`at`, `with`, `ranges`, `normalised`) and the clip-state
  operations (`recomp`, `addTake`, `remove`, `flatten`, `shift`, `keepWithin`, `eventsOf`).
- `Source/ProjectSessionTakes.cpp` (+ `ProjectSession.h/.cpp`, `ProjectSessionCapture.cpp`): global/track/effective
  record mode, take queries, comp edits (one undo step each), joining parts, Stop placement for Replace and New take
  (with punch), Capture MIDI following the mode, takes shifted with D37 growth, D90 punch trim and D92 split.
- UI: transport chip and menus (`MainComponent`), inspector Record row (`ChannelStrip`), T chip, REC caption, overflow
  and track menu entries, take lane rows/headers/painting, comp marks on parts, the Select comp drag and the part's
  Takes submenu (`Arrangement`), commands (`Commands.h`, `MainCommands.cpp`). `UI/DESIGN.md` updated.
- Schema 3 unchanged: new properties `composerRecordMode` (edit, track), `composerTakeLanes` (track, view state) and
  the `COMPOSER_TAKES` clip child. Older projects open as Global/Merge without takes.

Verification:

- `rtk proxy cmake --build build-tracktion-matched --parallel 8` — PASS.
- `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` — PASS 9/9. Style kit CTest PASS 1/1.
- `ProjectSessionTests --takes` (`Tests/TakesChecks.h`, also part of the ProjectSession test) — PASS: comp step
  function; modes, precedence, undo and persistence; New take into a part, comp by range, attack rule, editing through
  the comp, drawn note in the active take, split with takes, Delete take, Flatten, Take to new track, save/reopen of
  takes, comp and lane visibility; loop passes on empty space, a single pass as a normal part, joining two parts,
  Replace with and without punch, empty Replace, loop Replace; arrangement T chip, lanes, header click, Select drag
  comp and its undo.
- `TransportTests --takes` (`Tests/TakesNativeChecks.h`, CoreMIDI software ports, outside the sandbox) — PASS on 3
  runs: Merge as D15, track New take over global Merge (one undo step), Replace keeps the other take, loop New take
  with three passes making three takes with the last playing, save/reopen. `--recording` (D15/D19) and `--capture`
  (D65) — PASS.
- `CommandChecks`: 364 actions, the D66 actions searchable, categories, unavailable without takes or a pressed lane,
  assignable key. `ChromeAndToolsChecks`: the REC chip between Capture MIDI and Punch, counters clear at 1024 px.
- Real-component renders: [take lanes](Assets/D66/arrangement-takes.png), [comp drag](Assets/D66/arrangement-comp-drag.png),
  [after undo](Assets/D66/arrangement-takes-whole.png), [transport and inspector at 1024 px](Assets/D66/chrome-1024.png),
  [1240 px](Assets/D66/chrome-1240.png). Compared with the boards: same placement, colours and states; differences above.

Concurrency and persistence review (main agent): no audio-callback code changed. The input's merge flags are plain
members read by Tracktion when it applies a recording on the message thread at Stop; they are set just before the
transport records (after the inputs are rebuilt, which reloads their saved values) and restored right after Stop,
also when recording fails to start. All model edits run on the message thread inside Tracktion's undo history.

Known limits:

- Tracktion records in loop mode only for loops longer than 2 s (its own rule); a shorter loop refuses Record with the
  existing generic message. Pre-existing, not changed here.
- Joining parts for a New take moves the later parts' articulation directions into the first, but not their Region
  automation (D61.2), which is lost with the joined part.
- If the input's settings were saved by Tracktion during a Replace/New take recording, the overridden merge flags
  would be stored; nothing in the app saves input settings while recording.

Not verified: GUI launch and gestures in the app, listening, physical keyboard timing, very long or dense takes.

## Fix: New take did not create a take and the old take kept sounding — 2026-11-09

Reported by the user: global New take, armed MIDI track, record two bars, back to the start and record again: the
earlier notes were heard during the take and no new take appeared.

- Cause 1: the UI timer calls `updateMidiInputs()` during a take, which forced `mergeRecordings = true` on every
  assigned input, so Tracktion merged the take into the part. The native check had no timer and missed it. It now
  keeps merge off on the input of a running Replace/New take.
- Cause 2: nothing silenced the material a Replace/New take replaces. The target's parts ahead of the playhead (or
  under the loop) are now muted while the take records, outside the undo history, and unmuted at Stop before the take
  is placed (and when Record fails to start). With punch on they keep playing, so the lead-in is heard.
- Also: at the default 38 px track height the T chip did not appear, so a new take was invisible in the header. It now
  sits beside A n in compact headers too (the name gives it 30 px); take captions on a part need 48 px, below which the
  dashed section edges remain alone.

Checks: `TransportTests --takes` adds the reported case (global New take, armed track, another track selected, the
inputs refreshed every 100 ms during each take): the earlier take is not heard while recording, Stop adds take 2, the
part is unmuted, undo leaves take 1 unmuted — PASS 3/3. `ProjectSessionTests --takes` adds the T chip at the default
height ([render](Assets/D66/arrangement-compact-header.png)). Build PASS, CTest 9/9, `--recording` and `--capture` PASS.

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

### Implementation and evidence — 2026-11-09

Resolved differences from the board and the text above:

- The parts column appears while a take is edited even with one part (otherwise it shows only for several parts), so
  "Take n · name" is visible as drawn; an unrenamed take reads "Take n" alone.
- A single click on a lane header's name waits out the double-click time before playing the whole take, so a
  double-click renames without first changing the comp; a click elsewhere on the header, or the keyboard, acts at once.
- Tab order walks the arrangement rows (tracks and open take lanes, folders and the master skipped). The track-name
  Tab used to step by track index, which drifted when lanes or folders sat between tracks.
- The take lane focus for the height commands ends on any press in the arrangement outside a take lane (the existing
  rule of the take commands), not on a selection made elsewhere.
- Menus: the board's drop shadow is not drawn, per the `UI/DESIGN.md` no-shadow rule.

Implementation: `ProjectSessionTakes.cpp` (lane names and heights in `COMPOSER_TAKE_LANES`, `editTake`/`editedTake`/
`notePlays`, the `TakeFocus` scope, lane names shifted by Delete take and cleared by Flatten); `ProjectSession.cpp`
(note and controller reads of the edited take, the scope in `addNotes`, `editNotes`, `deleteNotes`, `splitNotes`,
`setControllerPoints`, selection returning to the comp); `Arrangement` (lane heights and seam, header name
double-click, rename field with row-order Tab, double-click on a lane part, menus, `Rename Take`/`Edit Take`, height
commands on the pressed lane, names in captions and readouts); `PianoRoll` (dimmed notes and velocity, the comp strip,
parts column caption); `Commands.h`/`MainCommands.cpp` (two commands, height availability). Context menus across the
app are drawn by the kit (`UI/ComposerStyleKit`): field surface, 22 px rows, divider separators, small ▸, destructive
entries in danger ([render](Assets/D66/context-menu.png)).

Verification:

- Build PASS; `ctest --test-dir build-tracktion-matched` PASS 9/9; style kit CTest PASS 1/1 (menu rows, separators,
  danger label, highlighted row, destructive label rule).
- `ProjectSessionTests --takes` PASS: names (default, rename, undo/redo, blank, out of range), heights (per lane, range,
  save/reopen), Delete take shifting names, Flatten clearing them; editing take 1 in the editor: all its notes listed,
  two silent; a note moved into its section plays, one moved out is silenced, comp unchanged, one undo step with the
  usual name; an unchanged edit leaves no step; a drawn note outside the sections is silent and only in take 1; delete;
  controller points stay in the take; leftward D37 growth keeps the other take's section in place; selecting returns to
  the comp. UI: name double-click, Tab/Shift-Tab through track and lane names, Escape, seam drag, Track Height command on
  the pressed lane and its undo, double-click on a lane part opens the take, parts column shown.
- `TransportTests --takes`, `--recording`, `--capture` (outside the sandbox) PASS.
- `CommandChecks`: 366 actions, Rename Take and Edit Take searchable and unavailable without a pressed lane.
- Renders compared with the board: [lane heights and names](Assets/D66/arrangement-take-lane-heights.png),
  [take in the roll](Assets/D66/roll-take.png), [context menu](Assets/D66/context-menu.png). Same placement and states;
  differences above.

Not verified: GUI launch and real mouse gestures in the app (double-click timing, seam hover cursor), listening.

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

## Closure — 2026-11-09

Accepted by the user ("bene chiudi"); the TODO line is removed from `TASKS.md`. Remaining unverified evidence, as listed
above: GUI launch and real mouse gestures in the app, listening, physical keyboard timing, and a full visual pass with
the system font.

