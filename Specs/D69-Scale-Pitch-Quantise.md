# D69 — Scale-constrained pitch quantisation

Status: specified 2026-11-12 from the composer interview; approved by the composer 2026-11-12;
implemented 2026-11-12 and accepted by the composer after a GUI check ("Provato, funziona"). Builds on
[D06 — Chords](D06-Chords.md) (project scale changes on the chord track, `chord::scaleAt`, `chord::inScale`)
and reuses the note source of [D68](D68-Split-Chord-To-Tracks.md) (selected notes, else the selected MIDI parts).

Revision 2026-11-13: the command is also the D102 drawer's **Scale quantize** section (live
preview, Cancel, and a Move to choice Nearest · Up · Down; Nearest keeps the rule below). The session
call delegates to the drawer function, so both share one path and the undo name. See
[D102](D102-MIDI-Functions.md#scale-quantize-addition-composer-2026-11-13).

## Goal

Move every out-of-scale note of a passage onto the scale in force, in one step, so a played or
pasted line fits the harmony without editing note by note.

## Behaviour (composer interview, 2026-11-12)

- **One command, no new UI.** *Quantise pitch to scale*, category Chords: the selected notes of the open
  piano roll, else every note of the selected MIDI parts (the D68 source rule). No dialog, no live
  constraint on drawing, dragging or MIDI input (out of scope).
- **Scale per note.** Each note uses the scale in force at its start (`ProjectSession::scaleAt`); with no
  scale change on the chord track that is the default scale (C major), as the scale rows show it.
- **Nearest degree, ties downward.** A note already in the scale is untouched. An out-of-scale note moves
  to the nearest scale pitch; at equal distance it goes down (the D59 Scale lock rule). If the chosen
  pitch falls outside 0–127 the nearest in-range scale pitch is used.
- **Only pitch changes.** Start, length, velocity, channel and per-note data are kept; notes are never
  merged or deleted. Two notes that land on the same pitch and overlap are both kept (decided here: the
  command never removes material; the existing overlap handling of the piano roll applies).
- **One undo step** named *Quantise pitch to scale*.
- **Refusals** (status message, no history): no notes; while recording; every note already in the scale
  ("Every note is already in the scale.").
- **Result**: status "N notes moved to the scale."
- **Command** (registry, Actions list, Commands search, user-assignable, no default key), available when
  the piano roll has selected notes or MIDI parts are selected and not recording. It also appears in the
  part menu after *Split chord into tracks*, with its live binding.
- **Note context menu** (composer request, 2026-11-12). Right-click on a note in the piano roll opens a
  menu for the note selection: a note outside the selection becomes the selection first; on empty grid
  the menu opens only while notes are selected. Entries: *Quantise pitch to scale*, *Split chord into
  tracks…*, *Chord track from selection*, each with its live binding and availability. It is the
  existing kit popup menu (as the controller-lane menu); ⌃-click stays the D06.3 chord gesture.

## Invariants

- Tracktion model and undo; the pitch mapping is a pure function (`composer::chord`) unit-tested apart
  from the session.
- No audio-thread work; no schema change.

## UI

No new component: one part-menu entry and the piano roll's note menu, both the existing kit popup menu
with live bindings. Library: `UI/Library/views/chord-lane.md` (part menu), `UI/Library/views/piano-roll.md`
(note menu).

## Acceptance

Automatic: mapping for each mode (in-scale untouched, nearest degree, ties downward, range clamp at 0 and
127); per-note scale from a scale change in the middle of a part; only pitch changes; selected notes vs
selected parts; refusals; one undo restores every pitch; command registered and in the part menu.
GUI check (command from the piano roll and the part menu) and listening are recorded separately.

## Implementation

- Pure mapping `chord::toScale` in `Source/ChordNotes.h`; session `ProjectSession::quantisePitchToScale`
  in `Source/ProjectSessionChords.cpp` (`setNoteNumber` under one transaction). Command
  `command::quantisePitchToScale` (`MainCommands.cpp`), flow in `MainComponent::quantisePitchToScale`,
  part-menu action 8 in `Arrangement::partMenu`; note menu `PianoRoll::popupNoteMenu` → `onNoteMenu` →
  `MainComponent::showNoteContextMenu`.

## Evidence (2026-11-12)

- `cmake --build build-tracktion-matched -j8`: app and tests build.
- `ctest` in `build-tracktion-matched`: 13/13 passed. `Chords` (`scaleQuantise`) covers every key and
  mode landing on the scale, in-scale notes untouched, ties downward, the harmonic-minor augmented
  second and the 0/127 edges; `ChordLane` (`ChordChecks::pitchToScale`) covers the per-note scale across
  a scale change, only pitch changing, the named undo step and its restore, the refusals, the registry
  entry, the command on a selected part, and the note menu (right-click on empty grid with no selection
  opens nothing; on a note it selects that note and opens the menu; the command then acts on it alone). `CommandChecks` count is 408; the part-menu check lists the
  new entry.
- GUI (composer, 2026-11-12): the note menu in the piano roll and the command; reported working by the user.
  A separate listening check is not recorded.
