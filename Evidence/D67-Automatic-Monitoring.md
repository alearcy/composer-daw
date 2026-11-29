# D67 — Automatic MIDI monitoring on arm or select · evidence

[Specification](../Specs/D67-Automatic-Monitoring.md)

## Implementation (2026-11-12)

- `ProjectSession`: `MonitorMode` (Auto/On/Off) in `composerMonitorMode` with the legacy `composerMonitor`
  written beside it; `AutoMonitoring` preference `autoMidiMonitoring` in the engine's properties file, default
  On arm or selection. `monitoring()` is now the effective state (On, or Auto with its condition met, and an
  exclusive MIDI route); routing in `updateMidiInputs` reads it. Selecting a track or folder, arming and a mode
  change reroute at once on the message thread; the transport timer's existing reconciliation also covers undo.
  A take snapshots the selection, so selecting during a take moves nothing. Presets drop the mode like the boolean.
- `setMonitoring(bool)` stays as On/Off; the speaker on header, strip and mixer cycles Auto → On → Off
  (`cycleMonitorMode`; the mixer applies the clicked strip's next state to every selected strip).
- `TrackStateButton::setMonitorMark` and `Source/MonitorButtonState.h` give every surface one lamp, mark and
  wording. Commands: `monitor` renamed **Cycle Track MIDI Monitoring (Auto/On/Off)** (stable ID, M); new
  `cycleAutoMonitoring` **Cycle Automatic MIDI Monitoring Mode** (unassigned, status feedback). 386 actions.
- Settings → MIDI: segmented control instead of the board's menu button (library rule: up to four exclusive
  choices). The track context menu keeps "MIDI Monitoring", ticked while the track monitors.
- No audio-callback code changed: routes change on the message thread through Tracktion's input targets, as
  manual monitoring did. `selectedTrackIdentity()` is read twice per selection change (O(tracks)).

## Evidence (2026-11-12)

- Build: `rtk proxy cmake --build build-tracktion-matched -j8` — PASS.
- `ctest` in `build-tracktion-matched`: 10/11 PASS. `FileImports` fails ("Reject a high-bit note byte before
  indexing") in another, uncommitted piece of work in the tree (`Tests/FileImportChecks.h`, `Source/DocumentXml.h`,
  `CMakeLists.txt`, `Tests/ProjectSessionTests.cpp`), not touched by D67.
- `Tests/CommandChecks.h` `checkAutomaticMonitoring`: default mode, new tracks on Auto, selection moves Auto,
  arm/selection/each mode, Manual silences Auto, the mode never dirties the document, cycle order through the
  shared command, one-step undo/redo, dual write of mode and legacy boolean, legacy mapping both ways, the
  display (accent A, secondary A, X), command discovery, an assigned key, save/reopen of track modes, and the
  preference read back by a new session. Command count 386.
- `TransportTests --recording` (CoreMIDI software ports, outside the sandbox): PASS, including the selected
  Auto track hearing live input, Off silencing it, a take on Off still monitored and Off restored at Stop, On
  arm silent until armed and immediate once armed; D15/D19 manual cases pass under Manual. `--capture`,
  `--takes`: PASS. `AudioRecoveryChecks`: Auto monitoring of the selected track keeps playback running.
- Real-component render `UI/Library/snapshots/monitor-states.png` matches the board: Auto live (accent A),
  Auto idle (secondary A), On (wave), Off (X), recording (wave), disabled (grey X).
- By hand (user, 2026-11-12): GUI gestures and listening in the running app reported working ("Funziona,
  chiudi D67"); the steps below were the checklist.
