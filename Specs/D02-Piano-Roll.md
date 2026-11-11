# D02 — First app and piano roll

Status: DONE — user accepted D02 on 2026-10-24.
Depends on E01. The retired D01 prototype (merged here on 2026-10-28) supplies historical editing
requirements, not the app model.

## Scope

Desktop JUCE app with selection, drawing, note movement/resize, multiple selection, velocity, snap, zoom, shortcuts, keyboard focus and accessible controls. Approved layout: central grid, left keyboard, velocity below. Product/design references: [PRODUCT](../PRODUCT.md), [DESIGN](../UI/DESIGN.md).

> The ivory, green and rust palette approved here was replaced on 2026-10-26 by the dark Composer
> style kit ([UI05](UI05-Dark-Surface-Adoption.md), contract in [UI/DESIGN.md](../UI/DESIGN.md)). The
> right inspector of that layout became the left channel strip in [D25](D25-Track-Inspector.md).
> Behavioural scope and evidence below stay valid; the visual description does not.

The authorized prototype included single-part save/open to preserve user work; it did not complete D03. Stop after delivery for manual testing. The user's later authorization to proceed enabled D03 but did not certify every pending D02 check.

## Merged predecessor — D01 MIDI note editing core (retired 2026-10-28)

D01 was the first, pre-Tracktion editing core: integer musical time independent of pixels and sample
rate, insert/modify/delete of single notes or atomic batches, one undo step per gesture, complete
validation before mutation, pitch 0–127, velocity 1–127, channel 1–16, notes kept inside the clip, and
deterministic snap including boundaries and overflow. It built and passed `MidiEditing` 1/1 against
JUCE 9.0.3 and carried no GUI, playback, persistence or recording claim.

Its code survives only as the historical editing library in `Source/MidiClip.*`, which the GUI does
not use, and as the optional editing-only build without `TRACKTION_ENGINE_SOURCE_DIR`. Every live
requirement it stated is now met by this task's Tracktion-backed model and by the piano-roll tasks
that extend it (D32 note entry, D34 part resize, D35 multi-selection fill, D36 paint/draw lengths,
D37 note-driven part growth). The requirements D39 (grid modes), D46 (several parts at once) and D47
(legato) still have to revisit are listed in `TASKS.md`, not here.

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
