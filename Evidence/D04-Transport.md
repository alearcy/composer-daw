# D04 — Transport and audible MIDI · evidence

[Specification](../Specs/D04-Transport.md)

## Implementation

`ProjectSession` owns Tracktion transport and device access. `MainComponent` adds one transport row in the existing editor. All tracks share one destination; clip MIDI channels remain unchanged. Choose None to stop/disconnect. Output selection opens immediately; Play applies the chosen route to all tracks, as one Tracktion undo transaction when routing changes. This can mark the project modified. Saved track routes remain in the Edit, but an app launch always requires explicit output selection before Play.

Position is measured in quarter notes, displayed from 1. Return commits position or BPM; Escape restores the display. Start stops and seeks to quarter 1; Stop holds position. Space toggles playback when focus is outside a text field. Tempo edits change the existing tempo segment at the current position, preserve the current musical position and use Tracktion undo. Imported tempo changes remain intact. Tempo changes, undo/redo and document replacement stop playback. A seek while playing continues playback from the new position (no count-in); a seek while recording stops. Output changes also stop; restarting is explicit.

The native audio output provides the sequencer clock; D04 opened no audio input (they arrived later in [D24](../Specs/D24-Audio-Input.md)) and provided no internal synthesizer. The direct track MIDI destination described here was later retired in favour of VirtualExternal in FX 1 ([F02](../Specs/F02-Plugin-Owned-Hardware-Routing.md)); legacy routes remain readable and undoably replaceable. Tracktion scans MIDI devices every second; the UI checks every 200 ms. Disconnection clears the selected output and requires explicit reconnection. Stop sends tracked note-offs, sustain-off, all-notes-off and all-sound-off on all 16 channels of the selected destination. Use a dedicated destination: cleanup affects other users of those channels. A physically disconnected instrument cannot receive cleanup and may require its own panic/reset.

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
