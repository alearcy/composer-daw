# D43 — Meter track and any time signature · evidence

[Specification](../Specs/D43-Meter-Track.md)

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
