# D66 — MIDI takes: merge, replace, new take, comping by selection · evidence

[Specification](../Specs/D66-MIDI-Takes.md)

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
- Real-component renders: [take lanes](../Specs/Assets/D66/arrangement-takes.png), [comp drag](../Specs/Assets/D66/arrangement-comp-drag.png),
  [after undo](../Specs/Assets/D66/arrangement-takes-whole.png), [transport and inspector at 1024 px](../Specs/Assets/D66/chrome-1024.png),
  [1240 px](../Specs/Assets/D66/chrome-1240.png). Compared with the boards: same placement, colours and states; differences above.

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
height ([render](../Specs/Assets/D66/arrangement-compact-header.png)). Build PASS, CTest 9/9, `--recording` and `--capture` PASS.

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
entries in danger ([render](../Specs/Assets/D66/context-menu.png)).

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
- Renders compared with the board: [lane heights and names](../Specs/Assets/D66/arrangement-take-lane-heights.png),
  [take in the roll](../Specs/Assets/D66/roll-take.png), [context menu](../Specs/Assets/D66/context-menu.png). Same placement and states;
  differences above.

Not verified: GUI launch and real mouse gestures in the app (double-click timing, seam hover cursor), listening.

## Closure — 2026-11-09

Accepted by the user ("bene chiudi"); the TODO line is removed from `TASKS.md`. Remaining unverified evidence, as listed
above: GUI launch and real mouse gestures in the app, listening, physical keyboard timing, and a full visual pass with
the system font.
