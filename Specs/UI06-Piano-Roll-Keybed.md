# UI06 — Piano-key keybed with sounding keys

## Scope

Turn the piano-roll keybed into a piano-style keyboard that lights up while a pitch sounds, and cut
the pitch names down to one per octave.

In scope:

- `Composer::Style::paintKeybed` overload that takes a 128-entry sounding flag array plus a colour.
- Piano-key rendering with real keyboard geometry: white keys run from the middle of the black key
  above to the middle of the black key below (row edges only at E–F and B–C), black keys are recessed
  and one row tall on a continuous light deck, and only `C` keys carry a name.
- `Source/PianoRoll.cpp` adopts the kit keybed instead of its own row painting.
- `ProjectSession` key-light source for live input: a `PhysicalMidiInputDevice::Listener` that counts
  held notes on the MIDI thread and publishes them as flags on the message thread.
- Key lights from playback: committed notes of the selected part under a running playhead.

Out of scope, and owned by other tasks:

- Clicking or dragging the keybed to audition or create notes, keybed zoom, and per-channel or MPE
  key colours.
- Recording preview capture, controller lanes ([D28](D28-MIDI-Controller-Lanes.md)) and piano-roll
  layout migration onto `layoutWorkspace`.

## Invariants

- One Tracktion model and one command registry. Key lights are display state only: no musical state,
  no history entry, no routing authority and nothing added to the undo transaction.
- The kit paints; the host decides what sounds. The kit receives flags and a colour and paints
  nothing else, so live input and playback share one cue.
- A lit key keeps its key geometry (white keys keep their black-key-to-black-key span, black keys
  stay recessed), so the keyboard stays readable while it is playing back.
- The kit paints from the supplied rectangle's own left edge: an offset area must place every key
  where the rectangle says, never at the graphics origin.
- One name per octave, on the `C` rows only, and never on a row too short to hold it.
- The lit colour is the selected part's track colour, matching the notes and the velocity lane.
- Live key feedback never blocks or allocates on the MIDI thread: plain atomics only, and no pointer
  to a device that the device manager no longer owns.

## Design decisions

- The user rejected the earlier "no piano silhouette" rule: at 18 logical pixels per row a piano
  keybed with one key per pitch is legible, and it is what a composer expects from the keybed. The
  desk is `capLight` with `background` black keys, reusing existing colour roles.
- Highlight is a fill of the key, not an added marker, so no second cue competes with the notes.
- Live lights follow audibility: they appear only while the selected track monitors (or the
  recording target is recording), which is when the composer actually hears the note.
- `PhysicalMidiInputDevice::Listener` is used rather than a second `juce::MidiInput` client, so the
  hardware is opened once, by Tracktion, and the keybed shows exactly what Tracktion receives.

## Acceptance — 2026-10-27

Closed as DONE on the composer's acceptance: "perfetto". Behaviour and look are accepted; the
separate limits stay as recorded (no automated live-MIDI or playback timing proof, no VoiceOver,
hardware, real-time/PDC or Windows evidence).

## Later decisions

Decisions taken during feedback. Where they differ from the text above, they win.

- The keybed is a real piano keyboard: seven equal white keys per octave anchored on the `C` row, black keys 1.25 rows high and 57 % wide, centred on their row; only `C` is named. Editor rows are lighter for white keys and darker for black keys, with seals at E–F and a darker line at B–C.

## Evidence

[History and evidence](../Evidence/UI06-Piano-Roll-Keybed.md).
