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

## Later decisions

Decisions taken during feedback. Where they differ from the text above, they win.

- A pressed key stays lit without an instrument. The hover cue is a solid accent fill without outline.

## Evidence

[History and evidence](../Evidence/UI08-Keybed-Audition-And-Hover.md).
