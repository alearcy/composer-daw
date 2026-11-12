# D67 — Automatic MIDI monitoring on arm or select

## Status

Interviewed 2026-11-12. Spec approved 2026-11-12 ("Approvo"); mockup approved 2026-11-12 after three comment
rounds. Implemented 2026-11-12; automated checks pass; check by hand passed 2026-11-12 ("Funziona, chiudi D67"). Done. Extends [D15](D15-MIDI-Recording.md) (Monitor and forced monitoring while
recording) and [D19](D19-Track-Controls.md) (arm, record target, the speaker button). Audio input monitoring
([D24](D24-Audio-Input.md)) is unchanged.

## Goal

Select or arm a track and hear the keyboard through its instrument without touching the speaker button, so
switching instruments while composing is one click. A track can still be forced on or kept silent.

## Requirement

1. **Global mode** — an application preference, not saved in documents and outside undo history:
   **Manual**, **On arm**, **On selection**, **On arm or selection** (default on first launch).
   It lives in Settings → MIDI and is reachable from a registered command (see Commands).
2. **Per-track monitor state** has three values: **Auto**, **On**, **Off**.
   - **On** monitors always (today's on). **Off** never monitors, except while recording (item 4).
   - **Auto** monitors when the global mode's condition holds for that track: it is the armed track (On arm),
     the active track (On selection; the primary selected track, not every track of a range selection), or
     either (On arm or selection). In **Manual** mode Auto behaves as Off.
3. **Effective monitoring** = On, or Auto with its condition met, or the track is recording. It replaces the
   saved boolean wherever routing is decided (`updateMidiInputs`) and wherever the speaker is drawn. Existing
   rules stay: only tracks that accept a MIDI route; a shared instrument route still monitors from one track
   only (`exclusiveMidiRoute`); tracks sharing an input stay independent, so with On selection only the
   selected track of several sharing one keyboard sounds.
4. **Recording** forces monitoring on for the take, even on Off (D15). Stop restores the track's state.
   Selection changes during a take do not retarget it (D19) and do not move Auto monitoring while recording.
5. **Live changes**: selecting, arming, disarming, changing the global mode or deleting a track recomputes
   routes at once on the message thread, without stopping playback (as manual monitoring does today). Selection
   and the global mode do not enter musical history; the per-track state does.
6. **Click gesture**: the speaker button cycles **Auto → On → Off → Auto** in one undoable transaction, on
   every surface (track header, channel strip, mixer). Changing it during a take is refused, as today.
7. **Compatibility**: a new `composerMonitorMode` track property (`auto` / `on` / `off`). Opening a document
   without it maps `composerMonitor = true` to On and anything else to Auto. Saving also writes
   `composerMonitor = (mode == on)` so older builds keep their manual behaviour. New tracks start on Auto.
   No schema bump.
8. **Audio** input monitoring stays explicit, default off, with the D24 warning; the auto mode never touches it.

## Display

The speaker shows the three stored states and, for Auto, whether it is currently live: Auto-live, Auto-idle,
On, Off, plus the recording override. Colour is never the only cue: tooltip and accessible title read e.g.
"MIDI monitoring: Auto (on — selected track)" with the live binding. The D24 **A** / **A!** audio badge must
remain distinguishable from the Auto mark. Exact glyphs come from the approved mockup (link below), recorded in
`UI/Library/components/track-state-button.md` in the same change.

Mockup approved by the user 2026-11-12 ("ok approvato"): [D67 Automatic Monitoring](https://claude.ai/artifact/QEHnZ665SSL5voPRhg1NHS).
Proposal (revised after user comment 2026-11-12): Auto draws a bold 9-px **A** after the speaker, in place of the
wave (accent when live, secondary when idle); the D24 audio badge stays bottom-right; On keeps today's wave; Off
draws an **X** after the speaker in place of the slash; recording looks like On; disabled is the
speaker and X in `disabled`, whatever the stored state, so it never reads as Auto idle.

## Commands

- `monitor` keeps its stable ID and default M; renamed **Cycle Track MIDI Monitoring (Auto/On/Off)**; acts on
  the selected track.
- New **Cycle Automatic MIDI Monitoring Mode** (Manual → On arm → On selection → On arm or selection),
  unassigned, in Actions and Commands search, with visible feedback of the new mode.
- Menus and tooltips show live bindings.

## Edge cases

- No track selected and none armed: Auto tracks are silent.
- Selecting a routing channel, folder or master: no MIDI track is active, so Auto MIDI tracks fall silent.
- Missing MIDI input: state retained, nothing routed (as today).
- Undo of a track-state change restores routing; undo of a selection does not exist.
- Two tracks on the same instrument route: unchanged D19/D25 rule, one monitors.

## Acceptance

Automated (`Tests/CommandChecks.h`, `TransportTests --recording`):
- Each global mode × each track state gives the expected effective monitoring for selected/armed/other tracks.
- Selecting another track moves Auto monitoring; arming moves it in On arm; Manual silences Auto.
- Off is forced on while recording and restored on Stop; selection during a take changes nothing.
- Cycle order, one-step undo/redo, refusal during a take, on header, strip and mixer.
- Legacy document mapping and dual write; save/reopen round trip; preference persists across sessions and never
  dirties a document.
- Command discovery, remapping and live hints for both commands.

By hand (separate evidence): with one keyboard on Any, click between two instrument tracks and hear each in turn
while stopped and playing; set one Off and confirm silence when selected, sound when recording; switch modes in
Settings. Real-component snapshot compared with the mockup.

## Out of scope

Automatic audio monitoring, tape-style/auto-input monitoring during punch, multi-track arm.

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

## Check by hand

1. With one keyboard on Any, two instrument tracks both on Auto, mode On arm or selection: click one track,
   play, click the other: each sounds in turn, stopped and playing. The speaker shows the accent A on the
   selected track only.
2. Click a speaker: A → wave (On) → X (Off). On keeps sounding when another track is selected; Off stays silent
   when selected; Record on that track sounds, Stop returns to Off.
3. Settings → MIDI → Automatic MIDI monitoring: Manual silences Auto tracks; Arm follows the record button;
   Selection follows the click.
