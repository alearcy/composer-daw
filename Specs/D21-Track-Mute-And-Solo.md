# D21 — Track mute and solo with drag painting

## Status

DONE 2026-10-25. Depends on D17/D18/D19. User acceptance: mute/solo buttons and pointer drag painting confirmed working in the native app.

## Acceptance

- Add two compact, independently focusable **M** (Mute) and **S** (Solo) buttons to every track header, usable at all D18 heights. Show accessible names, current states and tooltips; do not rely on colour alone.
- Clicking toggles that track's mute or solo through Tracktion's track state. Solo is additive: multiple tracks may be soloed. Preserve independent mute flags and use Tracktion's effective mute/solo behavior rather than a second audibility model.
- Pressing a button immediately determines the gesture's target state (the opposite of that first track's original state). While holding the mouse, dragging over the same button column on other tracks applies that same state to each crossed track: mute-to-mute or solo-to-solo, never both.
- Apply the target state, not repeated toggles. Revisiting a track does not flip it again; mixed initial states become consistent for visited tracks. Moving through blank space or unrelated controls does not change them. Track crossings must work with variable heights and vertical scrolling, including fast movement across intermediate rows.
- Mouse release, even outside the component, ends the gesture. Do not leave a stuck gesture or retarget deleted tracks. Keep selection, part dragging, resizing and inline renaming independent.
- A click or complete drag gesture is one undoable Tracktion transaction; undo/redo restores all affected flags. Persist mute/solo across save/reopen. Do not modify notes, clips, routing or record-arm state.
- Verify mute/solo behavior for supported instrument/audio and external MIDI paths, including safe release of sounding notes without retriggering held notes or disturbing unrelated destinations. Do not equate a lit button with proven silence.

## Actions and shortcuts

Register **Toggle Track Mute** and **Toggle Track Solo** in the shared D17 registry, Actions/keyboard configuration and Commands search, supporting assignable keystrokes and live hints. Commands target the selected track and share the button operation and availability rules. Drag painting is a pointer gesture over those operations, not a separate hardcoded shortcut.

## Validation required

- Automated: mute/solo combinations, additive solo, mixed-state drag painting, skipped/revisited rows, variable-height hit tests, gesture termination, stable targets, one-step undo/redo, persistence and command discovery/remapping.
- GUI launch and gestures: click/hold/sweep in both directions, fast crossings, scrolling, compact layouts, release outside, keyboard and accessibility.
- Listening: independently confirm intended audibility and restoration for supported playback/monitoring paths and no stuck notes.
- Hardware: record physical MIDI routing checks separately from software tests and listening. Critical real-time routing and note-cleanup validation must use the focused DSP specialist.

## Evidence

[History and evidence](../Evidence/D21-Track-Mute-And-Solo.md).
