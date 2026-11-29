# D19 — Track-local recording, monitoring and routing controls · evidence

[Specification](../Specs/D19-Track-Controls.md)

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
- Component-render inspection at 1040 × 740: 500px column with Big/Micro tracks, visible Input/audio Output/FX 1, independent monitoring and missing-input feedback. [Rendered check](../Specs/Assets/D19/implemented-minimum.png). This is not a native gesture test.

### GUI launch and gestures

- Native app launched successfully from `build-tracktion-matched/ComposerDAWApp_artefacts/Debug/Composer DAW.app`.
- Gesture automation blocked by macOS: `osascript is not allowed assistive access (-1728)`. Native menus, multi-track mouse/keyboard interaction, scrolling, all heights and VoiceOver remain unverified. No claim of full GUI acceptance.

### Listening and hardware

- Listening: **not performed**.
- Physical MIDI/audio hardware: **not tested**. Only temporary software CoreMIDI ports were exercised.

### Historical manual checklist (not independently verified)

In the native app, add multiple tracks; arm one then select another and Record/Stop; toggle monitoring separately; drag the shared divider through intermediate widths; choose MIDI input and audio-interface output independently of FX 1; verify Micro inline controls/overflow, scrolling, Tab/Return, remapped hints and VoiceOver at minimum window size. Listen to intended routes and confirm manual-monitor restoration after Stop. No D20 or later task started.
