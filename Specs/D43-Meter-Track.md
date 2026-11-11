# D43 — Meter track and any time signature

## Status

Implemented 2026-10-28, awaiting composer acceptance. Requested from the backlog as
"Meter tracks. Definire se 3/4, 4/4, 6/8 ecc.", then narrowed by the composer on 2026-10-28:
"per la meter track fai le modifiche necessarie al sorgente per accettare qualsiasi tipo di cambio
di tempo".

## Scope

1. **The document owns a meter map.** Any numerator 1–64 over 1, 2, 4, 8, 16 or 32, at any whole
   beat, any number of changes. The first change sits at beat 0 and cannot be removed.
2. **One bar grid everywhere.** The piano-roll canvas and ruler, the arrangement ruler and the
   pinned footer all read the same map: bar numbers, bar lines and the bar that contains a change.
   A change inside a bar ends that bar where it sits instead of stretching the previous meter.
3. **Meters are visible.** The piano roll's left ruler label reports the meter in force at the
   playhead instead of a fixed `4/4`; a ruler bar that starts a change also prints its signature
   (`5  6/8`) in both rulers.
4. **MIDI interchange keeps meters.** Import accepts any signature and any sequence of them, and a
   later signature at the same beat replaces the earlier one; an imported part ends on a bar of the
   imported meter. Export writes every meter of the document at its own beat, never a fixed `4/4`.
5. **One user entry point, in the registry.** `command::insertTimeSignature` ("Time signature…"),
   category Edit, no default keystroke, enabled outside text editing, listed in the Actions list,
   Commands search and the keybinding editor. Right-clicking the arrangement ruler opens the same
   menu for the bar under the pointer. The menu offers 4/4, 3/4, 2/4, 6/8, 9/8, 12/8, 5/4, 7/8, 5/8
   and, where a change sits on a bar, *Remove time signature change*.

Out of scope: a dedicated meter lane with its own row and drag handles (see *Remaining*), re-barring
or re-flowing existing parts when a meter changes, compound-meter beat grouping and beaming in the
piano roll, time-signature-aware quantise seeds, drawing a tempo curve (D42), SMF with SMPTE timing.

## Design decisions

- **Tracktion owns the map.** `Edit::tempoSequence` already models `TimeSigSetting` with numerator,
  denominator and `triplets`, bound to the edit's undo manager. Meters therefore save, reopen and
  undo with the document without a schema change: `.composer` stays schema 2, and an older project
  simply opens as 4/4. No new ValueTree, no migration.
- **The arithmetic is pure.** `Source/MeterMap.h` converts a sorted meter list into bars
  (`barsBetween`, `barAt`, `barLength`, `changeAt`). Rulers, canvas and MIDI import share it, so the
  three cannot drift apart, and the rules are testable without an edit.
- **Beats stay quarter notes.** `ProjectSession` already declares
  `lengthOfOneBeatDependsOnTimeSignature() == false`, so a bar in 6/8 is three quarter-note beats and
  in 5/8 it is 2.5. Nothing else in the model had to change unit.
- **Changes snap to whole beats.** Tracktion rounds an inserted time signature to the nearest beat.
  The UI snaps explicitly so the result is predictable; the *bar* grid may still land on a half beat
  (5/8, 9/8), which `barsBetween` handles because it accumulates `numerator * 4 / denominator`.
- **A change shortens the bar it interrupts** rather than re-barring the project. Moving content to
  realign with a new meter is a separate, destructive operation that the composer must ask for.
- **The click follows for free.** D30 already asks Tracktion for a bar accent, and the engine's click
  reads these same time signatures, so the metronome accents the first beat of a 3/4 or 6/8 bar
  without new code.
- **No new lane yet.** The composer asked for the source changes, so this task delivers the model,
  the interchange and a menu entry. A meter lane is an arrangement-view surface and belongs to the
  same design pass as the tempo track (D42) and the timeline rows: it needs `UI/` work, not a
  continuation of this patch.

## Implementation

- `Source/MeterMap.h` (new): `Change`, `Bar`, `isValid`, `barLength`, `changeAt`, `barsBetween`,
  `barAt`.
- `Source/ProjectSession.{h,cpp}`: `timeSignatures()`, `timeSignatureAt()`, `barsInRange()`,
  `setTimeSignature(beat, numerator, denominator)` (one undo transaction over insert plus values),
  `removeTimeSignature(beat)` (never the first). Import and export rewritten around the map; import
  part length now rounds to the imported bar.
- `Source/PianoRoll.cpp`: canvas bar lines drawn from the map in project beats and mapped through the
  part start and the live display shift; ruler bar numbers and change labels; the ruler label and its
  accessibility title report the live meter.
- `Source/Arrangement.cpp`: ruler bar numbers, change labels, pinned-footer bar grid, ruler
  right-click meter menu (`meterMenu`, `showMeterMenu`, `showMeterMenuAtPlayhead`).
- `Source/Commands.h`, `Source/MainCommands.cpp`: `insertTimeSignature` appended to the enum (IDs are
  never renumbered) and registered.

## Validation

Automated, 2026-10-28:

- Build: `ComposerDAWApp`, `ProjectSessionTests`, `TransportTests`, `MidiEditingTests`,
  `TracktionProbe`.
- `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` → **4/4 passed**
  (ProjectSession, Transport, MidiEditing, TracktionFeasibility).
- `Tests/MeterChecks.h` (new, run from `ProjectSessionTests`):
  - arithmetic: 4/4, 3/4, 6/8, 5/8 and 12/8 bar lengths; 4/4 and 3/4 sequences; a mid-bar range that
    keeps bar numbers; a change that shortens the bar it interrupts; 5/8 bars on half beats;
    `barAt`/`changeAt`; invalid numerators and denominators.
  - session: a new document is 4/4; set/replace/remove meters; bar grid for a mixed map; undo and redo
    of one change; invalid positions and meters refused; the first meter cannot be removed; save,
    new document, reopen keeps every position and value.
  - MIDI: a 3/4 file with a 6/8 change imports both meters, drives the bar grid, and rounds the part to
    beat 9; export writes 3/4 at beat 0 and 6/8 at beat 6 and nothing else; a file whose denominator
    is 1/128 is rejected without touching the open project.
  - the former "reject unsupported meter" check in `ProjectSessionTests` now imports the 3/4 file and
    asserts the meter is kept.
- Command registry check: 91 principal actions, including the new time-signature action.

Not covered here: composer GUI acceptance of the ruler menu and the ruler labels, listening, the
meter lane, accessibility of the menu with VoiceOver, Release builds and Windows.

## Remaining

- The dedicated meter lane (a row in the arrangement that carries the changes and can be dragged and
  edited in place) is still the other half of backlog item 13 and needs its own spec plus `UI/` work.
- The ruler menu offers nine common meters; a custom numerator/denominator still needs a control
  (D42's tempo inspector is the natural neighbour).
- Time-signature-aware behaviour elsewhere is untouched: quantise seeds, bar-snapped navigation, and
  loop or part-length commands keep their current rules.
