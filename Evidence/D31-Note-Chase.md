# D31 — MIDI state chase on locate · evidence

[Specification](../Specs/D31-Note-Chase.md)

## Implementation (2026-10-27)

- `Source/MidiChaseState.h` — message-thread snapshot builder, the audio-thread resolver, and the
  hazard-pointer registry (`Slot`, `Registry`). Snapshots contain only copied numbers, never
  `ValueTree` or clip pointers, so a snapshot can outlive the document.
- `Source/MidiStateChaseNode.h` — the graph node, inserted by `cmake/TracktionMidiSafety.cmake`
  between the clip MIDI nodes and the D21 pre-plugin gate. It emits at block offset 0.0, ahead of
  Tracktion's own 0.0001 clip chase, so an instrument receives state before the note that needs it.
- `ProjectSession`: `midiChaseEnabled()` / `setMidiChaseEnabled()` (application setting
  `chaseMidiStateOnLocate`, default on, stored in the session properties file) and
  `refreshMidiChase()`, called from Play, seek, record start, new/open/import and the setting
  change. Toggling it never dirties the document.
- Command `chaseMidiState` ("Chase MIDI state on locate", category Transport, no default keystroke)
  with the ticked Edit-menu row, the Actions list and Commands search, showing the live shortcut.
- `MidiControllerEvent` stores every 7-bit value scaled by 128 and playback sends `value >> 7`; the
  snapshot scales controller, channel pressure and aftertouch values back down on read.

## Revision (2026-11-11)

- A stopped transport reports an empty edit range, read as time 0, so the node's at-zero trigger used
  to resolve the whole snapshot on every audio block while stopped. It now fires once on arriving at
  zero; starting playback is a playhead jump and still chases.
- `scrub()` no longer calls `refreshMidiChase()` while stopped (see Model and threads).
- `acquire()` reports a publish that landed between its two loads apart from an empty slot. A locate
  that meets one stays pending and resolves on the next block, at that block's start, instead of
  being lost.

## Validation

- Build: `cmake --build build-tracktion-matched` clean; the Tracktion TU is regenerated from
  `cmake/TracktionMidiSafety.cmake` with the new anchor.
- Kit: `ctest --test-dir build-style-kit` 1/1.
- App: `ctest --test-dir build-tracktion-matched` 4/4 (MidiEditing, ProjectSession, Transport,
  TracktionFeasibility).
- Model (`Tests/MidiChaseChecks.h`): the setting is read back by a later session; a controller, a
  pedal, pitch bend and channel pressure set in an earlier part are resolved at a locate inside a
  later part; RPN data entry and program changes never become chase state; a controller owned by the part being played is not duplicated; aftertouch is
  resolved only for a held pitch and only inside the part that owns it; a muted part contributes
  nothing; turning the setting off publishes no snapshot and turning it back on republishes it.
- Render (`Tests/TrackStatePlaybackTests.cpp`, `D31 MIDI state chase render PASS`): the real track
  graph is stepped across a locate; nothing from a later part is sent at the project start; the
  earlier part's pedal, modulation, bend and pressure reach the graph in the locate block; Tracktion
  still chases the note of the playing part and sends the playing part's own controller once; the
  chased pedal precedes the chased note; with the setting off the earlier state is absent and with it
  on again the pedal returns.
- Commands: `Tests/CommandChecks.h` 83 registered actions, the chase toggle enabled, no default
  keystroke stolen, discoverable in search, and never dirtying the document; `Tests/ChromeAndToolsChecks.h`
  keeps the Edit menu projected from the registry and asserts the live tick.
- Not evidence: GUI gestures, listening, external hardware timing and patches, VoiceOver, Windows,
  Release builds.

## Evidence boundaries

Build/tests, GUI, listening, hardware and release remain separate claims, as everywhere in this project.
