# D65 — Retrospective record (Capture MIDI)

Status: DONE (2026-11-09). Spec and mockup approved by the user ("approvo"); fixed 2 s / 60 s values, no Settings control. Closed by the user ("ok chiudi il task") on the automated and native software-MIDI evidence; the user did not report GUI, listening or physical-keyboard results.

## Purpose and predecessors

Recover MIDI the composer just played without having pressed Record. Extends [D15](D15-MIDI-Recording.md) (recording, merge into parts, preview) and [D19](D19-Track-Controls.md) (arm/record target). Takes and comping remain [D66](../TASKS.md); the merge and loop rules below are deliberately provisional and must be revisited there (user, 2026-11-09).

## Interview — 2026-11-09

- Target: the record target (D19 rule: armed track, else the selected track). The user chose "selected track"; with no arm this is the same, and with an arm Capture follows Record so the two never disagree.
- Monitor off still captures: the track's chosen input is listened to whenever it is assigned.
- Stopped: the captured phrase starts exactly at the playhead, keeping its played timing (seconds converted through the tempo map from the playhead).
- Playing: notes land at the musical positions where they were played. With loop on, only the most recent loop pass is captured (provisional, revisit in D66).
- Amount: the last phrase — material after the last silence of at least 2 s (no notes held), or after the last Play/Stop/locate, whichever is later, up to 60 s.
- Insertion: as Record (D15): merge into an overlapping part on the target, else create a new part; one undo step (provisional, revisit in D66).
- Invocation: a registry command plus a transport button that lights when there is something to capture.

## Behaviour

- Command `Capture MIDI` (Transport menu, Actions, Commands search, assignable key, unassigned by default). Available when not recording, the record target accepts MIDI, its input is available and a phrase is buffered for that input. Live tooltip: name, binding, note count and length.
- Material comes from the target track's input (`Any` included). Several tracks sharing one input: only the target receives the phrase. Capturing consumes the buffered phrase, so pressing again does not duplicate it.
- Notes still held at the moment of capture end at that moment. Unmatched note-offs are dropped. Controllers, pitch bend and sustain inside the phrase are kept; channel handling matches Record.
- The new or merged part is selected afterwards. Undo/redo restores the previous state in one step named "Capture MIDI". Playback, if running, continues.
- During a take, after a stop/locate inside the phrase window, or when the phrase has no complete note, nothing is captured and the button stays disabled.

## UI

Approved mockup: [D65 Retrospective Capture](https://claude.ai/artifact/Htu88fMNtN3bxWGfy5gZcH) (approved 2026-11-09).

- New 28 px transport glyph after Record: back chevron plus record dot, 16 px, new kit `Icon::capture`.
- Disabled glyph `disabled`; ready `accent` (as loop/metronome when on); hover `text`; focus the shared 1.5 px accent edge. Record keeps the only red. No tile, border or underline.
- At the 1024 px minimum window the time (secondary) counter hides to make room; it returns from 1054 px. The bars counter always stays.

## Architecture

- Reuse Tracktion's per-device retrospective MIDI buffer (already enabled for every physical and `Any` input), set to 60 s through the engine property `retrospectiveRecord`. Timestamps are global stream time, the clock Tracktion maps to edit time.
- Composer owns phrase selection and placement on the message thread: split at 2 s silences, map stream time to edit time with the playhead mapping of the current Play segment (loop folding, last pass only), or anchor to the playhead when stopped. Tracktion's own `applyRetrospectiveRecord` placement does not handle loops or the stopped-at-playhead rule and is not used. If the buffer contents are not reachable through public API, add the smallest accessor to the existing build-local patching in `cmake/TracktionMidiSafety.cmake`; never edit the dependency checkout.
- Insert through Tracktion clips and history (`mergeRecordings` path as D15) in one transaction. No audio-callback work. The existing buffer appends on the MIDI input thread (pre-existing Tracktion behaviour, not the audio callback); consuming it uses its existing spin lock and may drop messages arriving during that instant from the buffer only, never from monitoring or recording.
- No schema change: nothing new is saved. Buffer contents are transient and cleared on document change.

## Acceptance

1. Stopped, Monitor off: play a phrase, press Capture: a part starting at the playhead with the played notes, velocities and relative timing; undo removes it, redo restores it.
2. Playing: notes land where played; with loop on only the last pass; a 2 s silence starts a new phrase; pressing twice does not duplicate.
3. Armed track differs from selection: Capture goes to the armed track. Shared input: only the target receives it. `Any` works.
4. Overlap with an existing part merges as Record does. Held notes are closed at capture time.
5. Button/command disabled while recording, without target/input, or with nothing buffered; enabled state, tooltip and binding update live.
6. Save/reopen keeps captured notes; no buffered material survives a document change.
7. Real-component snapshot of the transport at 1024 px and wider compared with the mockup.

Proof: focused native software-MIDI regression in `TransportTests` (as D15), command/registry checks, build and CTest. GUI gestures, listening and physical keyboard timing remain separate user evidence.

## Controller tail fix — 2026-11-09

A controller after the last note-off (typically a sustain release) now extends the part, so it is no longer saved outside the clip. Checks: pure `D65 a controller after the last note-off extends the part`; native `TransportTests --capture` sends sustain down before a note and up 0.5 beats after its note-off and requires the part to contain it. `cmake --build` PASS, `TransportTests --capture` PASS 2/2, `--recording` PASS, CTest 9/9.

## Suggested manual checks

1. Stopped, Monitor off: improvise, pause, play a short phrase, click the lit glyph: the part starts at the playhead with only the last phrase; Cmd-Z removes it.
2. Play along during playback, Stop, Capture: notes sit where you played them. With loop on, only the last pass.
3. Arm another track and keep a different one selected: Capture goes to the armed track. Try Any.
4. Glyph disabled while recording or with nothing played; tooltip shows the note count and the key you assign in Keyboard shortcuts.
5. At the 1024 px minimum window the time counter is hidden and nothing overlaps.

## Evidence

[History and evidence](../Evidence/D65-Retrospective-Record.md).
