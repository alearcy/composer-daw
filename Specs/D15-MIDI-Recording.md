# D15 — Track MIDI recording and monitoring

## Request

Enter notes by recording a selected track from a chosen MIDI input, alongside manual piano-roll editing. Track monitoring can be on or off; recording must always monitor the performance.

## Behaviour

- Select a track, choose **Track input**, and load an instrument or choose its external MIDI destination.
- **Monitor** controls live MIDI for that track while stopped or playing. Settings are independent when tracks share an input.
- **Record** records the selected track from the playhead, with monitoring forced on for that take. **Stop** commits editable Tracktion MIDI notes and restores the monitoring toggle's setting. Track selection changes do not retarget an active take.
- Existing notes are retained; Tracktion merges recording into overlapping parts or creates a new MIDI part. A recorded part on the selected track is selected after Stop. Manual note editing remains available.
- Input and monitoring settings use Tracktion state/history and persist in `.composer` files. Recording is undoable and redoable. Save stops and commits capture before writing atomically.
- Changing input, monitoring, output, tempo, position, instrument or document uses the existing stop/commit path. Missing inputs cannot start capture; their selection is retained and shown as unavailable.
- Native input destinations are runtime routing, rebuilt from track settings. Only the recording target is armed. Native context recreation before capture removes deferred route updates that could prematurely stop the take.
- Native MIDI device scans are suspended during capture. A change in the system MIDI inventory commits/stops the take before scans resume, protecting recorded notes from Tracktion device-list rebuilds.

## Scope

One selected track records at a time. Uses Tracktion capture, MIDI routing, clips and history; no custom audio-thread processing or dependency added. No audio recording.

## Validation — 2026-10-25

- Build: PASS — `rtk cmake --build build-tracktion-matched --target ComposerDAWApp TransportTests -j 4`.
- Automated non-GUI checks: PASS, 3/3 — `rtk ctest --test-dir build-tracktion-matched -R '^(MidiEditing|Transport|TracktionFeasibility)$' --output-on-failure`.
- Native software MIDI recording regression: PASS — `rtk proxy build-tracktion-matched/TransportTests_artefacts/Debug/TransportTests --recording` outside the sandbox with CoreMIDI access. Covers monitoring off/on, forced monitoring during capture, immediate first and later notes, editable pitch/velocity/duration, undo/redo, independent shared-input monitoring, only the selected recording target capturing, creation/selection of a recorded part on an empty track, persistence, preserving previous takes, MIDI hotplug and held-note unplug commit. The test polls for asynchronous macOS endpoint removal, matching the application timer.
- Focused `dsp-engineer` source validation identified deferred route-update and MIDI hotplug take-loss hazards; both addressed in the implementation and regression cases.
- GUI launch and gestures: deliberately not performed; user will test and report.
- Listening, physical MIDI keyboard/synth, latency and real hardware timing: not verified.
- OS-level audio-device/sample-rate changes during recording are not covered by the MIDI hotplug guard; Tracktion can rebuild capture buffers on that path. Keep audio configuration stable during a take.

## User acceptance

1. Select a track, an input and an instrument/output. With Monitor off, playing the keyboard while stopped should be silent; with Monitor on, it should sound.
2. Turn Monitor off, press Record and play. It should sound throughout capture. Stop, open the recorded part, and inspect/edit the notes. Monitor should return to off.
3. Play back; undo/redo the take. Save/reopen and verify notes/input/monitor state. Repeat on an initially empty track and check another track's monitoring remains independent.


## Any input and live recording preview — 2026-10-25

The user confirmed the initial recording feature works, then requested visible notes during capture and an **Any** MIDI input.

- **Any** uses Tracktion's existing All MIDI Ins virtual device, displayed alongside individual sources. All physical inputs are enabled for it; the track connects only to the combined destination, so a physical source does not record twice. The choice uses the existing saved input ID and Tracktion history.
- The existing 30 Hz display timer drains Tracktion's recording-note FIFO once on the message thread. Both views read the same transient visual cache; no MIDI/audio-thread work or project/history edits were added for painting.
- The piano roll shows incoming notes and velocity, with held notes growing until release. Notes use the selected part's local musical origin and are visible only when that part belongs to the recording track. The roll's display width can grow beyond the original part during capture.
- The arrangement shows a rust recording region and live note marks on the actual recording track, including an empty track before Tracktion creates its committed part. The timeline can grow with the recording.
- Note-off/channel matching and same-pitch retriggers mirror JUCE pairing. Stop clears the transient preview; Tracktion's committed notes replace it. Preview data is never saved or added to Undo.

Validation:

- Build PASS: `rtk cmake --build build-tracktion-matched --target ComposerDAWApp TransportTests -j 4`.
- Non-GUI tests PASS, 3/3: MidiEditing, Transport, TracktionFeasibility.
- Expanded native software MIDI test PASS: `rtk proxy build-tracktion-matched/TransportTests_artefacts/Debug/TransportTests --recording` with CoreMIDI access outside the sandbox. Two independent sources and channels appear in the preview before commit, held duration grows, release freezes the matching note, retriggers close correctly, monitoring/capture do not duplicate sources, specific input excludes the other source, Any persists, and an empty recording track has a live preview. Earlier recording/hotplug/persistence cases also pass.
- Focused DSP validation: source tracing confirmed native Any event forwarding and queue serialization; identified same-pitch retrigger handling and bounded draining, both incorporated and covered by the native test.
- GUI launch/gestures, rendered appearance and listening: intentionally left to the user. Existing GUI acceptance instructions remain applicable; additionally check live appearance in both views and Any with two keyboards/sources.

Known preview limit: Tracktion's visual FIFO holds 100 MIDI messages, including controllers. A burst or a stalled message thread can drop preview events; the authoritative recorded sequence uses a separate path and remains intact. Final committed positions may reflect Tracktion's recording timing adjustments rather than the raw live timestamp. This is a visual preview, not a latency measurement.


## Acceptance — 2026-10-25

The user accepted the completed recording, monitoring, Any input and live-note preview workflow and requested closing the goal. D15 is DONE. Automated validation and independent listening/hardware limitations remain recorded above.
