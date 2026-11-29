# D02 — First app and piano roll · evidence

[Specification](../Specs/D02-Piano-Roll.md)

## Implementation

ProjectSession owns Tracktion notes/history. PianoRoll previews gestures and commits once on release. MainComponent owns tools, inspector, shortcuts and unsaved-change protection. Schema-1 `.composer` files use atomic replacement; failed open/save preserves existing state. The D01 model is not used by the app.

## Evidence

- Build: Debug macOS arm64, Tracktion 3.5.0 / matched local JUCE 9.0.5; ComposerDAWApp built. Global JUCE unchanged. Root `Composer DAW.app` links to the Debug artifact under `build-tracktion-matched`.
- Automatic: MidiEditing, ProjectSession and TracktionFeasibility passed (3/3). Coverage includes atomic edits, musical gesture limits, non-finite input, identity, history, persistence and I/O failures without data loss.
- GUI via CUA: launch, insert, move time/pitch, resize, velocity, undo/redo, Cmd+A/arrows, F6 inspector focus, numeric editing, native save/open and cancellation of discard. Numeric commits were corrected for Return followed by Cmd+S; four example notes retained velocity 97. Zoom and accessible selection/control state observed.
- Visual review: ship for the D02 prototype only; empty/populated screenshots in `.impeccable/review/`.

## User acceptance

On 2026-10-24, the user explicitly confirmed D02 and requested moving it to DONE. This closes task acceptance. No individual test results were supplied with the confirmation.

## Independent verification limits

At implementation handoff, final-build drag marquee automation was inconclusive; user musical usability, full VoiceOver and other window sizes had not been independently verified. Listening, real timing, MIDI routing, Windows and distribution were not certified by D02. Manual procedure: [TEST_GUI](../TEST_GUI.md).
