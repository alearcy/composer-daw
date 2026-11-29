# UI08 — Keybed audition and pointer pitch cue · evidence

[Specification](../Specs/UI08-Keybed-Audition-And-Hover.md)

## Validation

2026-10-28, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

Automatic evidence:

- `cmake --build build-style-kit` and `ctest --test-dir build-style-kit --output-on-failure`: 1/1
  passed, including a new check that a hovered white key and a hovered black key differ from the
  plain deck, that an un-hovered neighbour keeps the deck colour, and that a hovering key which also
  sounds shows neither the plain deck nor only the sounding fill (the cue is over it).
- `cmake --build build-tracktion-matched` and `ctest --test-dir build-tracktion-matched
  --output-on-failure`: 4/4 passed.
  - `ProjectSession` (headless): the velocity ramp is monotonic from 127 at the left edge to 1 at the
    right; a press on the keybed lights that key in the part's track colour and a release returns it
    to the deck; a press with nothing to play it through reports itself in the status bar; the press
    leaves the history and the dirty flag untouched; hovering a note-area row lights that pitch with
    its own cue and sounds nothing; leaving the note area clears the cue.
  - `Transport` (rendered engine graph): a real pointer press on the keybed's `C4` key, rendered
    through `createEnginePlayer` with a hosted test instrument, reaches the instrument as a note-on
    at velocity 127 from the loud edge and between 1 and 8 from the soft edge of the same key; the
    release reaches it as a note-off; a drag across to `E4` retriggers at velocity 127 and leaves no
    earlier note held; the whole gesture changes neither the history nor the dirty flag. This is the
    sonic path proven as the instrument receives it, not as the composer hears it.

Not claimed:

- The rendered audition used a hosted test instrument, not a real AU/VST3, and nothing was heard: no
  listening, hardware, real-time/PDC, VoiceOver or Windows evidence, and no GUI gesture was performed
  by the agent here. The composer's own play-through in the running app is separate evidence.
- The velocity ramp was proven over the keybed's own column width; a different keybed width changes
  the pixel-to-velocity scale, not the direction.

## Follow-up — 2026-10-28: light without an instrument, hover without an outline

The composer reported two defects in the running app: a pressed key did not light when the virtual
instrument was not loaded, and the hover cue's outline was unwanted.

- Cause of the unlit key: the transport tick recomputes the key lights from the session every frame,
  and a failed audition never marked the pitch, so the light the press had set was cleared on the
  very next tick.
- Fix: the pressed key is the editor's own pointer state (`PianoRoll::auditionPitch`) and is merged
  into the lights on every recompute, so it stays lit for as long as the pointer holds it, even when
  the track has nothing to play it through. The status bar still explains why nothing sounds.
- Kit: the hover cue is a solid accent fill over the whole key body — no outline, no inset ring.
- Checks: the kit requires the cue's edge pixel to equal its interior pixel, and the headless
  `PianoRoll` check presses a key, runs `setPlayhead(0)` and requires the key to still be lit in the
  part's track colour.
- Evidence: kit 1/1 and app 4/4 passed after the correction. Not claimed: listening and GUI gesture —
  the composer's own play-through is separate evidence.
