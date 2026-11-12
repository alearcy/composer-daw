# D10 — MIDI reliability and musical acceptance

Status: Checkpoint 1 CLOSED 2026-11-05 on the user's declaration that it is tested ("considera il checkpoint come testato e chiudilo"); no
acceptance run, listening or device pass is recorded by the assistant. Checkpoint 2 (after automation, takes and chords) CLOSED 2026-11-12 on the same declaration ("considera il checkpoint come testato e chiudilo"); again no acceptance run, listening or device pass is recorded by the assistant.
Depends on D08/D09 and D11–D13. Stop after D10.

## Scope and acceptance

Validate a representative composition with the composer before starting audio editing: multi-track piano-roll editing, arrangement, undo/redo, MIDI import/export, VST3/AU/CLAP playback and save/reopen without lost notes, routes or instrument state. Include velocities, MIDI channels, sustain/controllers, tempo changes, long notes, repeated Play/Stop/seek and output/device changes. Compare expected musical events and rendered output where practical; fix demonstrated defects in their owning layers.

Record unsupported MIDI workflow requirements and resolve those needed for the composer's acceptance. Do not equate automated checks with perfect musical behavior. Listening and user acceptance, GUI/keyboard/accessibility, software timing and physical timing remain distinct evidence. Audio editing stays deferred; chord workflow is D06.
