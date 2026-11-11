# UI08 — Keybed audition and pointer pitch cue

## Scope

Make the piano roll's keybed an input surface: a key press sounds that pitch on the composer's own
track at a velocity taken from the press position, and the pitch row under the pointer in the note
area lights the matching key. This is the piano roll's keybed, not a separate master keyboard, and it
changes nothing outside the MIDI editor.

In scope:

- `Composer::Style::paintKeybed`: an optional `hoverPitch` on the sounding overload, painted as a
  faint accent fill plus an accent outline on that key, over the deck or over a sounding fill.
- `ProjectSession::auditionKeyDown/auditionKeyUp/auditionKeyUpAll/auditionedPitches`: one live MIDI
  note injected into the selected track through Tracktion's own live-input path
  (`AudioTrack::injectLiveMidiMessage`, the `LiveMidiInjectingNode` that physical input and note
  previews use), so the track's instrument plays and nothing else changes.
- `PianoRoll::Keyboard`: press, drag and release handlers, key hit testing against the same key
  geometry that is painted (black keys win over the white deck below), and the part's track-colour
  key light for the held key.
- `PianoRoll::keybedVelocity`: the column as a velocity ramp, 127 at its left edge and 1 at its right.
- `PianoRoll::Canvas`: the pointer's pitch row is reported while it moves over the note area and
  cleared when it leaves.

## Invariants

- One Tracktion model and one command registry. Audition is display and monitoring only: no clip,
  no note, no selection, no routing, no view-state and no undo transaction. A press must leave
  `canUndo()` and `isModified()` exactly as they were.
- The key lights from the pointer press itself, so the composer sees which key they hit even when the
  track cannot sound it; the reason is reported in the status bar instead of being painted.
- A velocity below 1 or above 127 is clamped, and the ramp is monotonic across the column.
- One press holds one key: a glissando releases the previous pitch before the next one starts, a
  release always sends the note-off, and leaving the keys while the button is down releases too, so
  no note can hang. Stop and panic release any held audition as well.
- The hover cue never sounds, never writes, and disappears when the pointer leaves the note area.
- Hover and sounding are different readings: sounding keeps the solid track-colour fill, hover adds
  only the accent cue, and a hovering key that is also sounding keeps both.
- The kit keeps owning the picture: the host passes a pitch and the kit paints the cue, exactly as it
  paints the sounding keys.

## Design decisions

- The velocity comes from the press position instead of a second control, because the column is the
  only horizontal axis the keybed has; the left-is-louder reading matches how a composer expects a
  keyboard to be struck, loudest from the outer hand.
- The audition goes through Tracktion's live-injection node rather than a second MIDI client or a
  hidden clip, so it reaches exactly the instrument the composer will hear during playback, with the
  same monitoring and mute behaviour.
- A failed audition still lights the key and states the reason, so a missing instrument is a message
  and not a silent gesture.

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
