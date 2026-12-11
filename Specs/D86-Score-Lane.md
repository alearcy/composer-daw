# D86 — Score lane in the MIDI editor

Status: spec and
[mockup](https://claude.ai/artifact/EYLyY5XGusMrDGNun4KReb) (boards "MIDI editor · score lane" and "Score settings · per track") approved 2026-12-09.
In implementation. Depends on [E06](E06-Display-Quantisation-Probe.md) (display quantisation probe). Builds on [D28](D28-MIDI-Controller-Lanes.md) (lane stack), [D46](D46-Multi-Part-Editor.md)
(several parts open), [D63](D63-Articulation-Lanes.md) (articulations), [D06](D06-Chords.md) (chords and key),
[D43](D43-Meter-Track.md) (meter) and [D17](D17-Commands-And-Keybindings.md) (commands). D117 (MusicXML export)
reuses its display quantisation, spelling, transposition and dynamics lane.

## Goal

While editing MIDI the composer reads what they wrote as notation, directly under the piano roll, without leaving
the editor and without the score ever changing what plays. The written result can be made cleaner or more faithful
to the performance, and when wanted, that written timing can be applied to the MIDI.

## Behaviour

### Placement and layout
- The score is a lane in the MIDI editor's lane stack (D28), resizable and collapsible like the other lanes, with
  its header in the keybed column. It is hidden until shown with **Show score lane**.
- One staff per track that has a part open in the editor (D46), in track order. Parts of the same track share the
  staff. When the staves do not fit the lane height, the lane scrolls vertically.
- Horizontal position is the piano roll's time axis: each written note sits under the note it comes from; bar
  lines sit under the piano roll's bar lines. The lane follows the piano roll's scroll, zoom and playhead follow;
  it has no horizontal scroll of its own. Where notes are too dense to read, the composer zooms in.

### Read-only, with two interactions
- The score never edits notes. A click on a written note selects the MIDI note(s) it comes from in the piano roll
  (shift adds to the selection); a selected MIDI note is highlighted in the score.
- A click elsewhere in a bar moves the playhead to that position.
- During playback the playhead crosses the lane and the notes sounding are highlighted.

### What is written
- Rhythm: notes, rests, ties, beams, tuplets, time signatures and meter changes from the meter track (D43).
- Pitch: key signature and enharmonic spelling from the key and chords (D06); otherwise inferred from the notes.
- Several voices on one staff (stems up/down), separated automatically.
- Articulation marks from the D63 articulation lanes.
- Dynamics (p, mf, f, hairpins) only from a **notation dynamics lane**: a lane of its own in the stack, usable with
  or without the score (**Show/hide dynamics lane**, "Dynamics (notation)" in "+ Add lane"), where the composer
  writes dynamics that change the score and never the sound. Nothing is inferred from CC or velocity. It uses the editor tools: a
  Draw click opens the ppp…fff menu, which also writes a crescendo or diminuendo one bar long, a Draw drag writes a
  hairpin (crescendo, reversible from its context menu),
  Select moves and resizes, Erase deletes. Marks belong to the part and each change is one undo step.
- Clef: chosen automatically: treble or bass by fewer ledger lines, a grand staff with an automatic hand split for
  a keyboard texture (never for a melodic part). A per-track override chooses treble, bass, alto, tenor, grand staff
  or a one-line rhythmic staff (rhythm only, for percussion and other rhythmic tracks). A grand staff's hand split is
  automatic, or fixed per track at C4 or G3 (the note and those above it in the upper staff).
- Notes more than three ledger lines outside the staff are written under an 8va / 8vb line.
- Transposing instruments: concert pitch by default; **Transposed score** shows the written part for the
  instrument (the instrument's transposition is set per track).

### Display quantisation
- Per track and saved with the project: a **Clean ↔ Faithful** slider, plus advanced settings: smallest note
  value (1/4 to 1/64), tuplets allowed (one switch: triplets within a beat or across two or four beats,
  quintuplets, sextuplets, septuplets), removal of very short notes and of overlaps. Changing them never creates an undo step on
  the MIDI and never changes playback; it marks the document modified.
- **Apply written timing to MIDI** writes the displayed start and length of the selected notes (all notes of the
  open parts when nothing is selected) back to the MIDI, in one undo step. It is the only path from the score to
  the MIDI.

### Visual style
- Dark, in the Composer style kit: light staff lines and glyphs on the dark lane background (SMuFL font),
  selected and sounding notes in the accent colours, no paper look.

### Commands
In the shared registry, with Actions entries, Commands search and user-assignable keystrokes, no default
keystrokes: Show/hide score lane, Show/hide dynamics lane, Concert pitch / transposed score, Cleaner score, More faithful score, Apply
written timing to MIDI. The lane also opens and closes from the "Score" entry of the editor's "+ Add lane" menu. Availability follows context (no open part: the score commands are disabled).

## Implementation limits
- One key signature per staff: the scale in force where the editor starts (chords still guide the spelling).
- Articulations are written as their row names over the staff.

## Out of scope
Editing in the score, page/print layout, part extraction, lyrics, chord symbols, MusicXML export (D117),
dynamics inferred from CC or velocity, percussion maps (drum notation per pitch).

## Acceptance
1. A freely played piano sketch (no strict metronome) reads cleanly at the default slider position: correct
   meter, readable rhythms, sensible hand split and spelling, judged by the composer.
2. Moving the slider or toggling transposed score never changes playback or the MIDI; only **Apply written timing
   to MIDI** does, in one undo step.
3. Clicking a written note selects its MIDI note; clicking in a bar moves the playhead; sounding notes highlight.
4. Written notes stay aligned with the piano roll at every zoom and scroll position.
5. Every command is in Actions and Commands search and accepts a user keystroke.
6. A real-component snapshot matches the approved mockup.

## Resolved points
- Display only, plus an explicit apply command (the composer asked for both: the view never edits, the command
  does).
- Time-aligned spacing over typographic spacing, so the score reads against the piano roll: our own renderer with
  the SMuFL font Bravura, no page-layout engine such as Verovio (composer, 2026-12-09).
- Dynamics come only from the notation dynamics lane.
- The dynamics lane is separate from the score lane and is not repeated inside it (composer, 2026-12-11).
- Dynamics are written with the editor tools; the hand split can be fixed (composer, 2026-12-09).
- Where the mockup's settings differ from the behaviour above (tuplet choices, short-note thresholds), the
  behaviour wins: one Tuplets switch and one short-note removal switch.

## Evidence

[History and evidence](../Evidence/D86-Score-Lane.md).
