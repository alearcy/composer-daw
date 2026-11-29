# D19 — Track-local recording, monitoring and routing controls

## Status

DONE — the user confirmed D19 works and requested completion. User acceptance closes the task; the independent test, GUI, listening and hardware evidence limits below remain unchanged.

## Recording interaction

The track record button arms/disarms one track without starting transport. Arming another track replaces the previous arm in one Tracktion history transaction; no multi-track capture is introduced. Global Record records the armed track, or the selected track when none is armed (D15 compatibility). Selection does not move the armed target. Arm, input and manual-monitor changes are unavailable during a take. Stop retains the arm and restores stored manual monitoring. Arming is persisted in Tracktion track state; the existing Tracktion input-instance recording flags are still enabled only for the active take. Input/output menus capture track identity, never a row index. The shared track column resizes continuously from 130 to 600px (further clamped to leave 180px of musical canvas). Wider headers reveal Input, audio Output and FX 1 controls, even at Micro height; narrow headers use overflow. Width is view state retained for the running app, not musical history.

## Acceptance

- Put compact recording and monitoring buttons plus track input and output selectors directly in each arrangement track header. Remove the equivalent track-specific controls from the application header; retain global transport Record/Stop and global audio-device settings.
- The recording button uses the supplied record-button styling; monitoring uses a speaker symbol. Preserve these user references in the repository:

  ![Record button reference](Assets/D19/record-reference.png)
  ![Monitoring speaker reference](Assets/D19/monitor-reference.png)

- Distinguish per-track record enable/arming from the global transport recording action. Reuse Tracktion's recording model and the established D15 recording workflow; document the exact interaction before implementation. Moving controls must not silently introduce unsupported multi-track recording.
- Each control addresses its own track, not whichever track happened to be selected previously. Keep track identity stable after selection changes, reorder, deletion, undo/redo and scrolling.
- Input choices retain existing None/Any/individual-source behavior and unavailable-device feedback. Output means audio: select an enabled output channel group of the currently configured audio interface, or follow its default output. Do not put instruments or MIDI destinations in this selector. The existing external-MIDI workflow remains a separately labelled command/overflow item. VI belongs to FX slot 1 of the Tracktion plugin chain; later serial effect slots are deferred. Loading/replacing/removing a VI must preserve an existing audio route. No unsupported buses.
- Preserve D15 monitoring semantics: stored manual monitoring state is independent of recording, recording temporarily enables monitoring, and Stop restores the stored behavior. Preserve existing restrictions on input/monitor changes during a take and safe routing changes.
- Controls adapt to all five D18 presets and custom heights, including Micro, without overlap or clipped hit targets. Use compact/overflow access where necessary; every action remains reachable on its track and via commands. Keep headers fixed during musical horizontal scrolling and aligned with their lanes vertically. Drag their shared right divider to resize the entire column fluidly; Escape cancels. Widen/Narrow/Reset commands provide keyboard access. Widening reveals additional controls rather than merely stretching track names.
- Provide distinct enabled/disabled, armed/recording and monitor states, meaningful tooltips, accessible names and keyboard focus; colour alone must not communicate state. Keep the established ivory/green/rust design.
- Reuse existing Tracktion state, routing and history rules; no parallel UI-owned routing/recording model. Preserve save/reopen behavior and safe handling of missing devices.

## Actions and shortcuts

- Reuse existing recording/monitor commands and stable IDs where semantics match. Register the track arm toggle, **Choose Track Input**, **Choose Track Output** (audio), **Widen/Narrow/Reset track column**, and the separate external-MIDI destination action in the shared D17 registry. Reuse the existing instrument command for FX slot 1.
- Every new action appears in the Actions/keyboard configuration list and Commands search and supports a user-assignable keystroke. Parameter choices can remain in selectors opened by those commands; do not hard-code device IDs into commands.
- Mouse controls, Commands and shortcuts invoke the same track operation. Commands use the selected track, preserve invocation context, report current availability/state, and show live bindings in hints. Native text editing stays unchanged.

## Validation required

- Automated: correct per-track targeting, state refresh, routing selection and unavailable devices, recording/monitor behavior, undo/reopen regressions, every height layout, command discovery/remapping/availability and live hints.
- GUI launch and gestures: native interaction with multiple tracks, selection changes, scrolling, compact heights, input/output menus, minimum window, keyboard focus and accessibility. Verify track-specific controls no longer occupy the app header.
- Listening: verify monitored input and playback reach the intended existing instrument/output and recording/Stop retain expected monitoring behavior. Record separately.
- Hardware: identify any physical devices/routes actually tested; do not infer hardware success from GUI or software tests. If implementation affects critical real-time routing/scheduling, use the required focused DSP validation agent; a layout-only relocation does not require it.

## Evidence

[History and evidence](../Evidence/D19-Track-Controls.md).
