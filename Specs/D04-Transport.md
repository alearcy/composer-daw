# D04 — Transport and audible MIDI

Status: DONE — user confirmed D04 passes on 2026-10-24.
Date: 2026-10-24. Depends on D03. Stop after D04.

## Acceptance

- Play/Stop, musical position and tempo use the existing Tracktion Edit.
- Route the arrangement to an available MIDI destination, with no internal instrument.
- Release notes on stop, destination change and shutdown; stop on destination removal.
- Report sequencer checks separately from GUI, listening and physical timing.

## Implementation

`ProjectSession` owns Tracktion transport and device access. `MainComponent` adds one transport row in the existing editor. All tracks share one destination; clip MIDI channels remain unchanged. Choose None to stop/disconnect. Output selection opens immediately; Play applies the chosen route to all tracks, as one Tracktion undo transaction when routing changes. This can mark the project modified. Saved track routes remain in the Edit, but an app launch always requires explicit output selection before Play.

Position is measured in quarter notes, displayed from 1. Return commits position or BPM; Escape restores the display. Start stops and seeks to quarter 1; Stop holds position. Space toggles playback when focus is outside a text field. Tempo edits change the existing tempo segment at the current position, preserve the current musical position and use Tracktion undo. Imported tempo changes remain intact. Tempo changes, undo/redo and document replacement stop playback. A seek while playing continues playback from the new position (no count-in); a seek while recording stops. Output changes also stop; restarting is explicit.

The native audio output provides the sequencer clock; D04 opened no audio input (they arrived later in [D24](D24-Audio-Input.md)) and provided no internal synthesizer. The direct track MIDI destination described here was later retired in favour of VirtualExternal in FX 1 ([F02](F02-Plugin-Owned-Hardware-Routing.md)); legacy routes remain readable and undoably replaceable. Tracktion scans MIDI devices every second; the UI checks every 200 ms. Disconnection clears the selected output and requires explicit reconnection. Stop sends tracked note-offs, sustain-off, all-notes-off and all-sound-off on all 16 channels of the selected destination. Use a dedicated destination: cleanup affects other users of those channels. A physically disconnected instrument cannot receive cleanup and may require its own panic/reset.

Scope: ProjectSession, MainComponent, CMake, TransportTests and documentation. Existing piano-roll/arrangement model and schema 1/2 compatibility are retained. No changes to dependency sources or global JUCE.

## Evidence

- Build: Debug macOS arm64, Tracktion 3.5.0 / local JUCE 9.0.5; ComposerDAWApp, ProjectSessionTests and TransportTests built successfully.
- Automatic: final `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed **4/4** (3.04 seconds): MidiEditing, ProjectSession, Transport, TracktionFeasibility. Transport covers default state, no implicit destination, invalid/non-finite positions and BPM, navigation/history separation, tempo undo/redo, musical-position preservation, persistence, unavailable destination and repeated Stop.
- Native software loopback: `rtk proxy build-tracktion-matched/TransportTests_artefacts/Debug/TransportTests --loopback`. Temporary CoreMIDI receiver; native Tracktion playback from two tracks, note pitch/velocity/order, advancing transport, held note-off and sustain-off at Stop, None stops, explicit reconnection, and receiver deletion clears the destination/stops. Final-build observed interval 0.125006 seconds for a nominal 0.125 seconds. This is software loopback evidence, not physical timing certification.
- Sandbox: default execution could not create the CoreMIDI receiver (`ffffd5af`). The loopback passed outside the sandbox with approval.
- Dependency limitation: deleting the active virtual receiver triggered three JUCE `juce_UMPOutput.cpp:133` debug assertions while the underlying port disappeared, before device rescanning completed. The process continued and the disconnect checks passed. No dependency patch was made. Abrupt physical removal remains a required test.
- GUI: app launch, transport controls and initial disabled Play/None state observed in accessibility tree and screenshot. Action automation was inconclusive (`The user changed...` guards and no observable edit); no BPM/seek/Play gesture is claimed. Screenshot `.impeccable/review/d04-desktop.png` at 1240×896. Independent visual review: ship at this viewport only.
- Design documentation comparison: ordinary extension preserves existing color/font/control-spacing tokens; DESIGN.md and its sidecar remain historical D02 artifacts and were not rewritten. Their single-part/no-playback scope and old geometry predate the current D03/D04 implementation. Impeccable does not recognize the native macOS platform in its catalog; no web conversion or unrelated metadata repair was performed.
- Graphify: traversal located existing ProjectSession/MainComponent owners. Graph health warns of a self-loop and collapsed relationships; source, build, tests and runtime checks supply separate evidence.
- Listening: not performed. Physical MIDI timing/hardware: not performed. Release/Windows, VoiceOver and minimum-window testing: not performed.

## User acceptance

On 2026-10-24, the user confirmed that D04 passes correctly. This closes task acceptance. The confirmation did not specify individual measurements or hardware scenarios; the implementation-time evidence and limitations above remain the record of what was independently checked.

## Manual acceptance procedure

1. Open `Examples/Arrangement-D03.composer`. Configure an external instrument or standalone synthesizer to receive the chosen MIDI destination and channels. Select that destination in MIDI out.
2. Press Play. Confirm both parts sound at their arrangement positions and the quarter field advances. Stop during a long note with sustain: no note should remain held.
3. Enter a quarter and press Return. Press Play and confirm playback begins there. Start returns to quarter 1 and stops. Check Space outside fields, and text editing inside fields.
4. Set BPM to 96 with Return, then undo/redo; save/reopen and verify the tempo. Check 20/300 limits and reject invalid text/positions without changing the project.
5. While playing held notes, choose another destination, choose None, close the app, and repeat with destination unplug/replug. Check cleanup, stopped state, visible disconnect message and explicit reconnection. Reset the physical instrument if it was disconnected before cleanup arrived.
6. Capture/listen to a timed MIDI passage through the actual hardware route; report latency/jitter and any stuck notes separately from loopback. Verify keyboard/VoiceOver access and minimum window size.

D04 is DONE following user acceptance. D05 was not started.

## Moving playhead — 2026-10-25

User-requested follow-up: show the transport cursor in both the arrangement and MIDI editor. Both views now receive one Tracktion transport beat snapshot at 30 Hz on the message thread. Existing status/device polling remains at 5 Hz. An ink line with a white contrast edge and ruler marker overlays clips/notes; repaint requests cover only the previous and current cursor strips and do not refresh/cancel editing gestures.

The arrangement uses absolute project beats. The piano roll subtracts the selected part's start, respects zoom/horizontal scrolling, spans ruler/grid/velocity without covering its scrollbar, and hides the cursor outside that part's range. Stop retains the current cursor position; Start/seek, part selection and project replacement update it. Navigation adds no musical history or dirty state. Viewport following/auto-scroll is not added.

Scope: ProjectSession's part-start accessor, PianoRoll, Arrangement, a shared playhead drawing helper and MainComponent's UI timer. No audio callback, playback scheduling, MIDI routing or plugin behavior changes.

Automatic proof: Debug arm64 app build passed; `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4 in 3.28 seconds. Transport regression checks cover an offset part, absolute-to-local position, moving the part and undo restoring its origin. Existing tests cover seek bounds and navigation cleanliness.

GUI proof: attempted native automation after resetting the session; the service returned `Sky Computer Use native pipe startup failed`. Moving-cursor appearance, stop/seek gestures, scrolling and editing-during-playback need manual confirmation. Listening/hardware/real timing were not repeated for this display-only change. Graphify was used for ownership discovery; its existing self-loop/collapsed-edge warnings remain unchanged.

Manual check: play a passage and confirm both cursor lines advance. Stop and seek/Start; both should follow. Select a part starting later in the project and confirm the piano-roll origin is local to that part. Zoom/scroll horizontally and edit a note during playback; confirm cursor alignment and uninterrupted dragging.

## Ruler click seeking — 2026-10-25

The user confirmed the moving playhead works and requested click-to-seek on both rulers. Primary clicks on the arrangement ruler seek in absolute project beats; its scrolled Timeline component supplies content coordinates. Primary clicks on the piano-roll ruler convert viewport pixels through the current zoom and horizontal offset, clamp to the selected part's visible time range, and seek relative to that part's project start. Secondary clicks and the arrangement's track-label corner do not seek.

Both actions reuse ProjectSession's validated seek path: stop and release notes, then move Tracktion's transport. Both cursor overlays and the position/Play controls update immediately through a navigation callback, without an editing refresh, part/track selection change or musical undo transaction. The piano-roll ruler exposes a pointing-hand cursor and a click description. No audio callback, scheduling, plugin or routing behavior changed; this is UI access to the existing seek operation.

Regression checks cover fractional part-relative seeking on an offset part, both part boundaries, rejection of negative/non-finite/out-of-part values without moving the transport, unchanged document dirtiness and undo availability, and preserved part/track selection.

Manual check: click several positions in each ruler while stopped and playing; confirm both playheads jump together and playback stops. Repeat after zooming/scrolling the piano roll, scrolling the tracks view and selecting an offset part. Verify clicks in notes/clips and track headers retain their editing/selection behavior. Validation: Debug arm64 build passed; CTest passed 4/4 in 3.34 seconds. Native GUI verification was attempted and returned `Sky Computer Use native pipe startup failed`; visual click confirmation remains pending. Listening/hardware checks were not repeated for this UI-only change.

## Ruler drag scrubbing — 2026-10-25

User-requested follow-up: move the playhead by dragging, not only by clicking the timeline. Both rulers now scrub. Pressing the arrangement ruler still performs the established click-seek (absolute project beats, clamped at zero, fixed track column excluded); dragging afterwards follows the pointer horizontally until release, including outside the ruler strip. The piano-roll ruler does the same in part-local beats through the existing zoom and horizontal offset, clamped to the part's length.

A press uses `ProjectSession::seek`/`seekInSelectedPart`, so playback stops once and both playhead overlays and the position/Play controls update through the existing navigation callback. Drag moves use the new `ProjectSession::scrub`/`scrubInSelectedPart`, which validate the same reachable range but do not halt an already stopped transport on every mouse move; a playing or recording transport is still halted through the seek path. Releasing the button ends the gesture, so later pointer movement does not seek. Unreachable scrub targets are rejected with the same message as seek, no musical history or dirty state is added, and selections are untouched. Dragging that starts on a part or track header keeps moving the part/selecting the track; only the ruler scrubs.

The arrangement ruler now exposes a pointing-hand cursor and reads "Click or drag the ruler to move the playhead"; the piano-roll ruler description reads "Click or drag to move the playhead". No audio callback, scheduling, plugin, routing, zoom or scroll behavior changed.

Automatic proof: Debug arm64 build passed; `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4 in 7.28 seconds. New checks simulate arrangement ruler press/drag/release (seeks 4, follows to 8.5 and 12, no seek after release, history and selection unchanged), a drag starting on a part that still moves the part to beat 2 without seeking, piano-roll ruler press/drag/release, and transport-level `scrub`/`scrubInSelectedPart` range validation including negative, out-of-part, non-finite and out-of-project values. Graphify located the ruler/mouse ownership; its pre-existing warnings are unchanged.

Manual check: press and drag along each ruler while stopped and while playing; confirm the playhead follows the pointer, playback stops on press, the position field tracks the drag, and releasing stops the follow. Repeat after scrolling the arrangement and zooming/scrolling the piano roll, and confirm dragging a part or a track header still edits as before. GUI proof: the rebuilt `Composer DAW.app` launched (PID recorded for the session) for hands-on confirmation; automated native gestures are not available here, so visual drag confirmation remains pending. Listening/hardware/real timing were not repeated for this UI-only change.

## Live locate and plugin loads during playback

User-requested change: moving the playhead while playing (ruler click/drag, markers, position field, rewind) no longer stops; playback continues from the new position in real time. `ProjectSession::seek` stops (releasing notes and closing the automation pass), moves the transport, then restarts through `startPlayback(false)`, which skips the count-in and republishes the D31 chase snapshot. A drag while playing relocates on every move through the same path. Recording still stops at a seek. Loading an instrument (`loadInstrument`) or an insert effect (`loadEffect`) on a track no longer stops the transport; Tracktion rebuilds the graph while playing. Rack edits, instrument removal and routing changes keep their existing stop.

Automated: TransportTests D99 (a locate while playing keeps playing, no count-in, music sounds at once) and ChannelStripChecks (loading an insert and an instrument keeps playback running). Listening during a live locate and a plugin load mid-playback remain manual checks.
