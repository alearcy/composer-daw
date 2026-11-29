# D65 — Retrospective record (Capture MIDI) · evidence

[Specification](../Specs/D65-Retrospective-Record.md)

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
- Real-component renders: [1024 px](../Specs/Assets/D65/chrome-1024.png) (glyph disabled after Record, time counter hidden), [1240 px](../Specs/Assets/D65/chrome-1240.png), [ready glyph](../Specs/Assets/D65/chrome-transport-capture-ready.png) (state forced in the harness because no MIDI is buffered there). Compared with the approved board: same position, glyph, colours and counter fallback; differences listed above.

Concurrency review (main agent): no audio-callback code changed. The message thread takes Tracktion's buffer spin lock briefly at about 4 Hz for an O(1) summary, and for a copy only when that summary, the target or the segment changed. The MIDI thread only try-locks, so it never waits; a message arriving during that instant is dropped from the retrospective buffer only (Tracktion's existing behaviour), never from monitoring or a take. A dropped note-off would make that captured note run to the next attack of the same key or to the end of the phrase. The device is held by `shared_ptr` during access. `getAdjustSecs` and `lengthInSeconds` are plain doubles shared with the audio/MIDI threads, read and written as Tracktion itself does. Segment boundaries come from 30 Hz sampling, so a Play/Stop/locate boundary can be up to one tick early.

Not verified: native app launch and gestures, physical keyboard timing, listening, sustained dense controller streams, loop capture with real playback (the loop path is covered by the pure checks only), device or sample-rate changes during buffering.

## Closure — 2026-11-09

The user closed the task after the summary above. The steps below were offered for manual acceptance and were not reported as performed; they remain useful checks for D66, which revisits merge and loop rules.
