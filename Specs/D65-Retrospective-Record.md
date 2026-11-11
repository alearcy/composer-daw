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

## Implementation and evidence — 2026-11-09

Resolved differences from the approved text and board:

- There is no Transport menu (the menus are File, Track, View, Window; Record is not in them either). Capture MIDI is in Actions/Commands search under Transport, with an assignable key (unassigned by default), and on the transport glyph.
- Selection after capture follows Record (D15): the part is selected when the target is the selected track; capturing to an armed track leaves the user's selection unchanged.
- A phrase never crosses a Play, Stop or locate; capturing after Stop still places a phrase played during playback where it was heard.
- Hover and keyboard focus use the kit's ToolButton behaviour (glyph 12 % brighter; the shared focus ring), not the board's `text` hover and accent edge.
- The 1024 px fallback hides the time counter whenever it would overlap the right-hand group, computed from the layout rather than a fixed 1054 px threshold.

Implementation:

- `Source/RetrospectiveCapture.h`: pure phrase selection and placement (segments, 2 s silence, 60 s window, retrigger/held-note closing, controllers in the gap moved to the first attack, last loop pass with clipping at the loop end, stopped anchoring at the playhead).
- `Source/RetrospectiveBufferAccess.inl` + `cmake/TracktionMidiSafety.cmake`: two accessors compiled inside the generated Tracktion playback TU, where `RetrospectiveMidiBuffer` is defined; a size/last-timestamp summary and a copy, each under the buffer's own spin lock. No dependency file is edited.
- `Source/ProjectSessionCapture.cpp` (+ `ProjectSession.h/.cpp`): 30 Hz transport segments in stream time (playhead mapping including Tracktion's graph latency compensation, as its recording does), per-input consumption, take exclusion (during recording and at Stop), reset on document change, buffer length 60 s (engine property and `updateRetrospectiveBufferLength`), cached pending phrase, and `captureMidi()` through `MidiInputDevice::addMidiAsTransaction` (merge as Record) in one "Capture MIDI" undo step.
- UI: kit `Icon::capture` (`UI/ComposerStyleKit/Source/ComposerStyle.h/.cpp`, StyleTests glyph containment), `captureButton` after Record, tooltip with live binding and "n notes, x s", updated at about 4 Hz; registry command `command::captureMidi` (appended ID). `UI/DESIGN.md` updated.
- Tests: `Tests/CaptureChecks.h` (pure selection in the default Transport run; native `TransportTests --capture`), `Tests/CommandChecks.h` (352 actions, search/category, unavailable state, assigned key in the glyph tooltip), `Tests/ChromeAndToolsChecks.h` (glyph position/colour, counter fallback at 1024/1240/1440, ready-state render).

Verification:

- `rtk proxy cmake --build build-tracktion-matched --parallel 4` — PASS (all targets).
- `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` — PASS 9/9 (51.6 s). The first full run reported ProjectSession failed once; its output was not kept. The test then passed alone, in a second full 9/9 run and in four further direct runs. The cause is not established.
- `rtk proxy build-tracktion-matched/TransportTests_artefacts/Debug/TransportTests --capture` (CoreMIDI software ports, outside the sandbox) — PASS on 4 consecutive runs after fixing a test-only iterator bug (two `parts()` copies) that had caused a SIGBUS in the test lambda. Covers: nothing to capture, Monitor off, 2 s phrase split, stopped placement at the playhead with pitch/velocity/timing, selection, no duplicate on second capture, one-step undo/redo, merge into an overlapping part, take exclusion, playing placement after Stop (placed within 0.01–0.05 beats of the heard position at 120 BPM), armed Any-input target with another track selected.
- `TransportTests --recording` (D15/D19 regression) — PASS.
- `rtk ctest --test-dir build-style-kit --output-on-failure` — PASS 1/1.
- Real-component renders: [1024 px](Assets/D65/chrome-1024.png) (glyph disabled after Record, time counter hidden), [1240 px](Assets/D65/chrome-1240.png), [ready glyph](Assets/D65/chrome-transport-capture-ready.png) (state forced in the harness because no MIDI is buffered there). Compared with the approved board: same position, glyph, colours and counter fallback; differences listed above.

Concurrency review (main agent): no audio-callback code changed. The message thread takes Tracktion's buffer spin lock briefly at about 4 Hz for an O(1) summary, and for a copy only when that summary, the target or the segment changed. The MIDI thread only try-locks, so it never waits; a message arriving during that instant is dropped from the retrospective buffer only (Tracktion's existing behaviour), never from monitoring or a take. A dropped note-off would make that captured note run to the next attack of the same key or to the end of the phrase. The device is held by `shared_ptr` during access. `getAdjustSecs` and `lengthInSeconds` are plain doubles shared with the audio/MIDI threads, read and written as Tracktion itself does. Segment boundaries come from 30 Hz sampling, so a Play/Stop/locate boundary can be up to one tick early.

Not verified: native app launch and gestures, physical keyboard timing, listening, sustained dense controller streams, loop capture with real playback (the loop path is covered by the pure checks only), device or sample-rate changes during buffering.

## Controller tail fix — 2026-11-09

A controller after the last note-off (typically a sustain release) now extends the part, so it is no longer saved outside the clip. Checks: pure `D65 a controller after the last note-off extends the part`; native `TransportTests --capture` sends sustain down before a note and up 0.5 beats after its note-off and requires the part to contain it. `cmake --build` PASS, `TransportTests --capture` PASS 2/2, `--recording` PASS, CTest 9/9.

## Closure — 2026-11-09

The user closed the task after the summary above. The steps below were offered for manual acceptance and were not reported as performed; they remain useful checks for D66, which revisits merge and loop rules.

## Suggested manual checks

1. Stopped, Monitor off: improvise, pause, play a short phrase, click the lit glyph: the part starts at the playhead with only the last phrase; Cmd-Z removes it.
2. Play along during playback, Stop, Capture: notes sit where you played them. With loop on, only the last pass.
3. Arm another track and keep a different one selected: Capture goes to the armed track. Try Any.
4. Glyph disabled while recording or with nothing played; tooltip shows the note count and the key you assign in Keyboard shortcuts.
5. At the 1024 px minimum window the time counter is hidden and nothing overlaps.
