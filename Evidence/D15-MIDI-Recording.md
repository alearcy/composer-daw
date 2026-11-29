# D15 — Track MIDI recording and monitoring · evidence

[Specification](../Specs/D15-MIDI-Recording.md)

## Validation — 2026-10-25

- Build: PASS — `rtk cmake --build build-tracktion-matched --target ComposerDAWApp TransportTests -j 4`.
- Automated non-GUI checks: PASS, 3/3 — `rtk ctest --test-dir build-tracktion-matched -R '^(MidiEditing|Transport|TracktionFeasibility)$' --output-on-failure`.
- Native software MIDI recording regression: PASS — `rtk proxy build-tracktion-matched/TransportTests_artefacts/Debug/TransportTests --recording` outside the sandbox with CoreMIDI access. Covers monitoring off/on, forced monitoring during capture, immediate first and later notes, editable pitch/velocity/duration, undo/redo, independent shared-input monitoring, only the selected recording target capturing, creation/selection of a recorded part on an empty track, persistence, preserving previous takes, MIDI hotplug and held-note unplug commit. The test polls for asynchronous macOS endpoint removal, matching the application timer.
- Focused `dsp-engineer` source validation identified deferred route-update and MIDI hotplug take-loss hazards; both addressed in the implementation and regression cases.
- GUI launch and gestures: deliberately not performed; user will test and report.
- Listening, physical MIDI keyboard/synth, latency and real hardware timing: not verified.
- OS-level audio-device/sample-rate changes during recording are not covered by the MIDI hotplug guard; Tracktion can rebuild capture buffers on that path. Keep audio configuration stable during a take.
