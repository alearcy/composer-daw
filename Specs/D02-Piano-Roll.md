# D02 — First app and piano roll

Status: DONE — user accepted D02 on 2026-10-24.
Depends on E01. The retired D01 prototype (merged here on 2026-10-28) supplies historical editing
requirements, not the app model.

## Scope

Desktop JUCE app with selection, drawing, note movement/resize, multiple selection, velocity, snap, zoom, shortcuts, keyboard focus and accessible controls. Approved layout: central grid, left keyboard, velocity below. Product/design references: [PRODUCT](../UI/Library/README.md), [DESIGN](../UI/Library/README.md).

> The ivory, green and rust palette approved here was replaced on 2026-10-26 by the dark Composer
> style kit ([UI05](UI05-Dark-Surface-Adoption.md), contract in [UI/DESIGN.md](../UI/Library/README.md)). The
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

## Evidence

[History and evidence](../Evidence/D02-Piano-Roll.md).
