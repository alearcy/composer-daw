# D117 — MusicXML export

Status: spec and [mockup](https://claude.ai/artifact/A1KoGPfuVvt5WGwFuSDSvG) approved 2026-12-10. Implemented;
acceptance in MuseScore open. Builds on [D86](D86-Score-Lane.md) (display quantisation, spelling,
transposition, notation dynamics), [D63](D63-Articulation-Lanes.md) (articulations), [D06](D06-Chords.md) (chords and
key), [D43](D43-Meter-Track.md) (meter) and [D17](D17-Commands-And-Keybindings.md) (commands).

## Goal

The composer hands the sketch to an orchestrator, who opens it in their own notation program and starts from
readable parts, not from raw MIDI. The file must open well in any common program; MuseScore is the reference.

## Behaviour

### Export
- **Export MusicXML…** opens a dialog: the MIDI tracks that have notes (the selected tracks ticked, or all unmuted
  ones when none is selected), the range (whole project or loop range, extended to whole bars) and, per track,
  **Slurs from legato**. Export then asks for the file (`.musicxml`, MusicXML 4.0, uncompressed).
- Exporting never changes the project. The file is written whole or not at all; a failure is reported.
- One instrument per ticked track, in track order, named as the track; a grand staff is one instrument with two
  staves. Muted parts and notes, inactive takes and articulation keyswitches are not written.

### Written content
- Rhythm, voices, clefs, hand split, spelling and 8va as the D86 score lane writes them, with each track's saved
  score settings.
- Time signatures, every key change from the scale track (inferred per track when there is none), and tempo: a
  metronome mark at each tempo step. A ramp, or a drawn curve (steps in one direction no more than a quarter apart,
  spanning at least a quarter), is "rallentando" or "accelerando" with the marks it leaves and arrives at; steps all
  within a quarter are one jump.
- Transposing instruments are always written transposed, with the transposition declared so the orchestrator can
  switch to concert pitch.
- Dynamics and hairpins only from the notation dynamics lane.
- Chord symbols from the chord track, once, above the first instrument.
- Articulations, recognised from their row names (case ignored): staccato, staccatissimo, spiccato (staccato),
  tenuto, accent, marcato, trill and tremolo become real marks on the notes; legato becomes slurs; every other name
  is written as text where it starts. "arco" is written when a track leaves pizzicato.
- Slurs from legato (per track, on by default for single-line tracks, off otherwise, never on a grand staff): notes
  that overlap the next one as played are joined under one slur. Staccato notes are never slurred. A legato
  articulation is slurred whatever the switch says.

### Commands
**Export MusicXML…** is in the shared registry and the File menu, with no default keystroke; disabled when no MIDI
track has notes.

## Implementation limits
- A bar cut short by a meter change in the middle of it is not written as a short bar.
- The D78 transpose track is not applied, as in the score lane.
- Dynamics belong to their part and are not repeated with a looped part.

## Out of scope
Page layout, part extraction, rehearsal marks from markers, lyrics, `.mxl` compression, MusicXML import, percussion
maps (a rhythm clef exports as a one-line staff), dynamics inferred from CC or velocity.

## Acceptance
1. A project with piano, a B♭ clarinet, a horn in F and strings with an expression map opens in MuseScore with no
   corruption warning, with the expected instruments, bars, meters, keys, tempo, chords, dynamics and marks.
2. MuseScore's concert pitch switch shows the clarinet and horn at the sounding pitch.
3. Notes and rhythms match the D86 score lane for the same range.
4. Exporting leaves the project unmodified.
5. The command is in Actions and Commands search and accepts a user keystroke; the dialog matches the approved
   mockup.

## Resolved points
Composer, 2026-12-10: the reader is an orchestrator; tracks and range are chosen in the dialog; transposing parts are
written transposed; articulations are mapped by name; slurs are switched at export; no dynamics are invented;
chord symbols are included, markers are not; acceptance is checked in MuseScore.

## Evidence

[History and evidence](../Evidence/D117-MusicXML-Export.md).
