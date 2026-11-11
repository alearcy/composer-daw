# D18 — Fluid track resizing and five height presets

## Status

Implemented and automatically verified, 2026-10-25. Native gesture and accessibility acceptance remains manual. D19 not started.

## Acceptance

- Resize an individual arrangement track smoothly by dragging its lower edge. Show a vertical-resize cursor and update the header, lane, parts and note previews together; do not snap continuous dragging to presets.
- Offer a **Track Height** submenu in the track context menu with exactly five named presets: **Micro**, **Mini**, **Normal**, **Big**, **Jumbo**. Indicate an exact preset match; an intermediate custom height must not falsely mark a preset.
- Define and document the five logical-pixel heights and safe minimum/maximum during implementation, keeping Normal consistent with the existing default where practical. Compact layouts must accommodate D19 without overlapping controls or losing access to actions.
- Track heights are independent. Keep the header column fixed horizontally and aligned during vertical scrolling. Variable heights must be respected by hit testing, selection, part creation/movement, recording previews and the Add Track affordance.
- Retain heights across save/reopen using Tracktion-backed project state, with a safe Normal fallback for older projects or invalid values. Reuse Tracktion history; one completed resize gesture is one undoable change, not one per mouse movement. Escape cancels the resize without changing musical content.
- Preserve track range selection, context menus, clip editing and the independent MIDI-editor divider gesture. Resizing must never move parts or alter notes/routing.

## Actions and shortcuts

- Register each of the five preset actions and keyboard-accessible **Increase Track Height** / **Decrease Track Height** equivalents for continuous resizing in the D17 shared registry.
- All actions appear in the Actions/keyboard configuration list and Commands search, support assignable keystrokes, and share the same operation as mouse/menu entry points. Defaults may be unassigned to avoid conflicts.
- Commands act on the selected track; a context menu targets its clicked track consistently with existing track selection. Disable commands without a valid target or at the relevant height limit. Show live binding hints.

## Validation required

- Automated: independent variable-height layout/hit tests, all presets and custom heights, bounds, cancellation, one-step undo/redo, persistence/legacy fallback, scrolling and existing editing regressions; command discovery, remapping, disabled states and menu hints.
- GUI launch and gestures: native edge dragging, every preset, multiple tracks, both scroll axes, compact/minimum-window layouts, keyboard focus and accessibility. Record separately from automatic tests.
- Listening and hardware: not required for layout changes; no audio-thread or scheduling changes in scope.

## Evidence

### Implementation

- Logical-pixel presets: **Micro 24**, **Mini 30**, **Normal 38**, **Big 76**, **Jumbo 152**. Continuous range: **24–320**, rounded only to logical pixels, never to presets. Increase/Decrease change height by **4 px**, clamped to the limits. All seven commands default to Unassigned; assign keys in **Keyboard...** or invoke through **Commands...**.
- `Source/TrackHeight.h` defines the shared sizes. `ProjectSession::setTrackHeight` validates a live track, writes `composerTrackHeight` onto its Tracktion state, and creates one history transaction. Missing, malformed, fractional, non-finite and out-of-range values fall back to Normal. XML's numeric-string attributes remain readable; no schema bump is required.
- The timeline caches derived cumulative row geometry for painting/hit testing. Headers remain horizontally fixed; parts, note marks, recording overlays, track hits, part creation/movement and Add Track use the same geometry. Compact rows keep their name and clipped part label/note band; future D19 controls must use a compact layout/menu fallback rather than overlap these targets. Track... and Commands remain available at every height.
- Drag within 3 px of a track's lower edge (header or lane). A vertical-resize cursor identifies the target. Only a local geometry preview changes during dragging; mouse-up commits once. Escape cancels; a stationary gesture creates no history or modified state. Ordinary editing keys are consumed during a resize. MIDI-editor divider behavior is unchanged.
- Track Height contains exactly five presets, ticked only on exact matches, with live shortcut hints. It affects the clicked track, including inside a range selection; keyboard/search actions affect the selected track. Range selection and batch deletion retain their existing behavior.

### Automatic checks

- `cmake --build build-tracktion-matched -j 4` passed with local Tracktion Engine/JUCE 9.0.5. No dependency checkout was modified.
- `ctest --test-dir build-tracktion-matched --output-on-failure`: **4/4 passed**. The session gate covers preset/custom heights, independent tracks, invalid values/targets, save/reopen and schema-1 fallback, preview without project mutation, Escape, stationary gestures, one-step undo/redo, min/max clamping, both-axis scrolling/header hits, selection/movement/creation on unequal lanes, and existing editing regressions.
- `Tests/CommandChecks.h` verifies all **47** registered actions, five preset search/invocation paths, exact/custom ticks, live hints, remapping, height-binding persistence across restart, text-editing protection, limit availability and no-target rejection. New focused checks are in `Tests/TrackHeightChecks.h`.
- A three-repeat session gate passed during validation. The old Add Track Return test exposed its fixed 20 ms asynchronous-delivery assumption; it now waits up to 500 ms for the posted click instead of assuming delivery in one dispatch slice.
- Inspected the automated five-height component render at `/tmp/d18-heights.png`. It shows aligned headers/parts and note bands, including Micro. This is not a native-window gesture or VoiceOver test.

### GUI launch and manual acceptance

- Launched `build-tracktion-matched/ComposerDAWApp_artefacts/Debug/Composer DAW.app` with `open -n`; verified its running process. Native mouse/keyboard gestures, both-axis scrolling at minimum window size and VoiceOver were **not** exercised automatically.
- Check: create several tracks; drag lower edges to intermediate sizes; press Escape during one drag; verify one Undo/Redo per completed drag. Try all five presets, save/reopen and verify independent sizes. Move/create parts on short/tall rows; scroll both axes and check fixed headers and Add Track. Open/resize the MIDI editor separately.
- In Keyboard..., assign Increase/Decrease and a preset, confirm live menu hints and search invocation, test height limits and native text-field editing. Check Track... and command navigation with the keyboard and VoiceOver.

### Listening and hardware

Not required and not performed. No DSP, scheduling, routing or audio-thread code changed.
