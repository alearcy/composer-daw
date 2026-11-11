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

### Implementation

- Track-local ring/dot record-enable button, speaker monitor button and overflow at every height; wider headers expose input/audio-output/FX-1 selectors even at Micro height. Armed = filled dot; recording = square; monitor on = speaker wave, off = slash. Names, native focus, titles and live shortcut hints complement colour.
- Shared column divider supports continuous 130–600px widths, independent of track height, including intermediate pixels and Escape cancellation. Width is clamped to retain musical canvas. Names, ruler, parts, playhead, hit tests, fixed-scroll headers and controls follow the same geometry. Narrow layouts use overflow; wider layouts reveal selectors. Labels ellipsize at 11px with full tooltips.
- Removed selected-track instrument, MIDI destination, input and monitor controls from the app header. Global Record remains beside transport; global Audio settings is unchanged.
- Added stable command IDs for track arm/input/audio output, widen/narrow/reset column, and external MIDI. All are remappable, initially unassigned. Existing monitor and instrument IDs are preserved; the instrument action is labelled Choose track FX slot 1 (VI). Total registry: 54 commands.
- Explicit-identity input/audio-output/MIDI-output/monitor model operations reject stale targets. Asynchronous routing menus retain identities across selection changes; deleted/reopened targets are ignored. Existing instrument loading, missing-device feedback, history and safe route changes are reused.
- Selection changes during an armed take are preserved on Stop; the recorded part remains on the armed track. Input/arm/monitor changes cannot interrupt an active take. Output/instrument changes retain the established stop-before-reconfiguration behavior.
- Audio output enumerates enabled Tracktion WaveOutputDevice channel groups of the active interface. Selection uses TrackOutput state/history, stopping transport before graph reconfiguration. Native default routing remains available; missing explicit routes display unavailable and are retained rather than redirected. Audio settings enables additional channel groups globally.
- FX 1 uses the existing first Tracktion ExternalPlugin slot. VI loading only converts a legacy MIDI route to default audio; existing audio destinations remain unchanged through replacement/removal and persistence. No additional effect slots or chain editor implemented.
- No DSP, audio callback, scheduler or input-instance routing algorithm changed; native Tracktion output routing and D15 capture are reused. This is message-thread route configuration, not custom real-time processing.

### Automatic tests

- Matched local Tracktion/JUCE Debug build: `cmake --build build-tracktion-matched -j 4` passed.
- `ctest --test-dir build-tracktion-matched --output-on-failure`: **4/4 passed**.
- Extended `Tests/CommandChecks.h`: 54 registered actions; routing discovery; arm remapping/live hints; per-track targeting independent of old selection; single-arm replacement and undo/redo; stale/missing-device rejection; save/reopen; deletion/undo; Stop preserves manual monitoring; 24/30/38/76/152/83/320px heights × 130/220/400/600px widths, focusability, non-overlapping hit targets and fixed horizontal positions; continuous 443px drag, Escape cancellation, width clamps and width commands; widened compact-row FX slots; old app-header controls absent.
- `TransportTests --recording`: **passed**, using temporary software CoreMIDI ports. The armed second track records despite first-track selection; no other track captures; rejected input/arm/monitor changes leave capture running; Stop retains arm/manual state. Existing monitoring, persistence, Any/individual inputs, live previews and hotplug checks also passed. This is software-only evidence, not listening, physical timing or hardware proof.
- Native `TransportTests --audio-settings`: passed. Enumerated and selected **Output 1 + 2** using a targeted per-track audio route; verified independent routes, undo/redo, unavailable-output rejection and save/reopen. This is configuration/model evidence, not a measured signal through physical outputs.
- `TransportTests --hosted`: passed with the existing silent test VI and native clock; VI remains first plugin and preserves the selected audio output through load, removal/undo and reopen. Headless hosted checks also retain a deliberately unavailable stored output across VI loading and reopen.
- Component-render inspection at 1040 × 740: 500px column with Big/Micro tracks, visible Input/audio Output/FX 1, independent monitoring and missing-input feedback. [Rendered check](Assets/D19/implemented-minimum.png). This is not a native gesture test.

### GUI launch and gestures

- Native app launched successfully from `build-tracktion-matched/ComposerDAWApp_artefacts/Debug/Composer DAW.app`.
- Gesture automation blocked by macOS: `osascript is not allowed assistive access (-1728)`. Native menus, multi-track mouse/keyboard interaction, scrolling, all heights and VoiceOver remain unverified. No claim of full GUI acceptance.

### Listening and hardware

- Listening: **not performed**.
- Physical MIDI/audio hardware: **not tested**. Only temporary software CoreMIDI ports were exercised.

### Historical manual checklist (not independently verified)

In the native app, add multiple tracks; arm one then select another and Record/Stop; toggle monitoring separately; drag the shared divider through intermediate widths; choose MIDI input and audio-interface output independently of FX 1; verify Micro inline controls/overflow, scrolling, Tab/Return, remapped hints and VoiceOver at minimum window size. Listen to intended routes and confirm manual-monitor restoration after Stop. No D20 or later task started.
