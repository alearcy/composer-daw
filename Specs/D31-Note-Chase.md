# D31 — MIDI state chase on locate

## Status

DONE 2026-11-11, closed by the composer. Implemented 2026-10-27. Composer acceptance 2026-10-27: "funziona".
Automated evidence below; listening, GUI gesture sweep, hardware timing, VoiceOver and Release were not run
before closing.
Registered at the composer's request: chase must restore the whole MIDI state, not only a note that is
sounding when playback starts in the middle of it.

## Requirement (composer answers, 2026-10-27)

- Chase covers the **whole MIDI state** of the track, not a single note: controllers, pitch bend, channel pressure and polyphonic aftertouch.
- Program and bank changes are **out** of scope.
- A chased note keeps today's semantics: Tracktion re-sends the note-on at the locate point, so the attack restarts and the remaining length sounds. No mid-note attack skip.
- State is reconstructed **per track**: a pedal held from an earlier part still applies when playback starts in a later part. Part-local state alone would lose it.
- The behaviour is an **application setting**, default **on**, persisted, toggled through the shared command registry with a user-assignable keystroke, an Actions-entry, Commands search and a live tooltip.
- Order: **D31 before D28**. Chase reads controller data that already exists in the part; D28 (controller lanes) is editing and display of the same data.

## Behaviour

1. A locate — Play from a new position, a playhead seek, a ruler scrub, a loop wrap, a graph rebuild — starts the transport with the state that was in force at that edit time.
2. For every MIDI channel used by the track, chase sends the last value of each of:
   - MIDI CC 0–127 *except* the parameter-number plumbing listed below,
   - pitch bend,
   - channel pressure,
   - polyphonic aftertouch, but only for pitches that are actually held at the locate time (a note of the same channel starts before and ends after it).
3. Chase messages are injected at the start of the first block after the locate, before the note events, so an instrument receives state before the note that needs it.
4. State is per track and spans every MIDI clip on that track, in edit-time order.
5. Notes are unchanged: Tracktion's own per-clip chase keeps re-sending a note-on for a note that started before the locate and has not ended.
6. Nothing is sent when the setting is off, and nothing is sent when the transport continues contiguously.

## Exclusions and reasons

- **RPN/NRPN plumbing, CC 6, 38, 96–101.** These are parameter edits, not standalone state; replaying the data-entry controller without its parameter-number context would write the wrong RPN and corrupt a synth's state. Tracktion's own per-clip chase replays the complete (N)RPN sequence for the playing clip, so nothing is lost there.
- **Program/bank.** Out of scope by the composer's decision.
- **MPE-mode clips.** Tracktion reconstructs expression per allocated MPE channel (`MPEStartTrimmer`); a channel-keyed snapshot would fight it, so MPE-mode clips contribute no state.
- **Looped clip content** (`loopStartBeats`/`loopedSequenceType`). Editing and playback of looped clip content is not a composer workflow yet; the snapshot reads the clip's own sequence and does not expand a loop.
- **SysEx.** Not MIDI state that can be replayed safely mid-stream, and the existing track MIDI path already rejects payloads longer than three bytes.

## Model and threads

- **Snapshots are built on the message thread** from the existing `te::MidiClip` sequences (`MidiList` controller events and notes). No parallel controller model and no audio-thread access to `ValueTree` or clips.
- Snapshots are rebuilt at every locate the composer initiates (Play, seek) and when the setting or document changes. A snapshot does not depend on the position, so a ruler scrub does not rebuild it on every move: the press goes through seek and Play republishes before the first block. Building must not touch the undo history or the document's modified state.
- Publication to the audio thread uses a fixed `Slot` per track: an atomic current pointer plus an audio-thread hazard pointer, with retired snapshots freed on the message thread only after no hazard refers to them. No allocation, lock or file access on the audio thread; the node emits into the preallocated MIDI buffer.
- The registry lock is only taken while publishing, clearing or sweeping on the message thread, and
  while a graph is built (a slot is requested when the node is constructed). `process()` takes no
  lock and touches no reference count.
- The injected node sits **upstream of the track's plugin chain and after the clip MIDI nodes**, so the instrument or the external route receives the state, and the existing D21 pre-plugin MIDI gate still owns scoped mute cleanup and pedal ownership.
- At most one document is open at a time (existing `ProjectSession` invariant), so the slot registry is process-wide and cleared when a document is replaced.

## Commands

- New registry ID appended after `metronome`: `chaseMidiState`, name "Chase MIDI state on locate", category Transport, no default keystroke, tooltip describing the behaviour; available whenever text editing is not focused.
- Visible in the Edit menu as a ticked row reflecting the live setting, in the Actions list, and in Commands search; the keystroke shown in the menu comes from the live binding.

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
