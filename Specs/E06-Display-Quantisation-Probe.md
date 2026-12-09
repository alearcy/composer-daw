# E06 — Probe: display quantisation and score rendering

Status: acceptance met 2026-12-09 (automated and on screen); closed when its merge into `main` has a green CI run. Gates [D86](D86-Score-Lane.md) (score lane); D117 (MusicXML export)
later reuses its results.

## Scope

Prove, on the composer's own freely played MIDI, that Composer can turn notes into readable notation and draw it
aligned with the piano roll's time axis, before D86 builds the lane. Nothing in the Composer app changes: no
command, no UI, no `.composer` schema change. MusicXML export is out of scope (D117).

Decided in the interview: our own renderer with the SMuFL font Bravura (SIL Open Font License), drawn with JUCE;
no page-layout engine (Verovio and similar are not evaluated).

## Setup

- Isolated `Research/ScoreProbe`, built only when its CMake option is set, like `Research/TracktionProbe`.
- The transcription core (MIDI notes, meter, key → written events) is plain C++ with no GUI dependency, so D86 and
  D117 can move it into the app unchanged if the probe passes.
- Bravura is fetched as a pinned dependency in `cmake/fetch-dependencies.sh` (font and its metadata JSON); its
  licence is recorded in the probe README.
- Fixtures: 2–4 MIDI files of the composer's own sketches played without a strict metronome, in
  `Research/ScoreProbe/fixtures/`, with the meter and key the composer intends for each. They stay on the composer's
  Mac (git-ignored: the repository is public); without them the timing check uses a generated sketch.

## What the probe builds

- Display quantisation with a **Clean ↔ Faithful** parameter and the advanced settings of D86: smallest note
  value (1/4, 1/8, 1/16, 1/32, 1/64), tuplets allowed (one switch), removal of very short notes and of overlaps.
- Tuplets: within a beat, triplets, quintuplets, sextuplets, septuplets and 32nd-note triplets (duplets and
  quadruplets in compound meters); across two beats, quarter-note triplets over a half note; across a bar of four
  beats, half-note triplets. Clean favours the simpler kinds; an exact input keeps the simplest grid that holds it.
- Rhythm: notes, rests, ties across beats and bar lines, beams, tuplets, meter changes.
- Voice separation on one staff (up to two voices per staff), automatic clef, grand staff with an automatic hand
  split.
- Enharmonic spelling from a given key (and chords when provided), otherwise inferred.
- Time-aligned rendering: each written note's x is the time of its source note at a given zoom; glyphs from
  Bravura via its metadata; dark style of the Composer style kit.
- A mapping from every written note back to its source MIDI notes (D86's click-to-select and apply-timing use it).
- Composer feedback 2026-12-09 on the Moses cue:
  - Held notes never disappear: a note held under later notes continues as tied heads in the chords that follow.
  - Where two voices cannot hold a texture (a pad changing one note at a time, a chord whose notes end apart, a
    rolled chord whose entries end together) it is written as one voice of chords, held notes tied into each.
  - With both voices free, a lower voice in use keeps the notes nearer its pitch; a bar whose upper voice only
    rests is one voice; a second voice's rests stand clear of the other voice's notes.
  - A keyboard texture (a bass more than an octave under other notes at a fifth of the onsets, notes on both sides
    of middle C) gets a grand staff; a melodic part never does, whatever its range. Automatic clefs are treble or
    bass, by fewer ledger lines.
  - Clef choices by hand: treble, bass, alto, tenor, grand staff and a one-line rhythmic staff (pitch ignored).
  - Notes more than three ledger lines above the staff (below a bass staff) are written an octave lower (higher)
    under an 8va (8vb) line, two octaves under 15ma; the line runs while its notes stay above two ledger lines and
    across rests shorter than a half note. The lane grows to fit what is written.

## Acceptance

Evidence is recorded per kind and kept separate.

Automated, headless (`ctest -R ScoreProbe`):

1. Strictly quantised input round-trips: every written note has the input's start, length and pitch, at every
   slider position. The one exception is a legato overlap, as sample-library legato lines are programmed: a note
   still sounding when the next note of its line starts, and gone by the one after, is cut where the next starts.
2. Determinism: the same input and settings give the same written result.
3. Bars are complete: the written durations of each voice sum to the bar length of the meter in force.
4. Every written note maps to at least one source note and every kept source note maps to one written note.
5. The slider is monotonic: moving towards Clean never makes notes start on a finer subdivision of the beat and
   never adds tuplets. Note lengths may grow, as Clean absorbs short rests into the note before.
6. Each fixture is transcribed at every zoom of a fixed set in under 50 ms on the composer's Mac (Release).

Manual, on screen (`ScoreProbe --gui`):

7. A window shows a fixture as piano roll and score lane one above the other, with zoom, scroll and the slider;
   written notes stay under their source notes at every zoom.
8. The composer judges each fixture at the default slider position: correct meter, readable rhythms, sensible hand
   split and spelling (D86 acceptance 1).

## Out of scope

MusicXML export, the app's lane, commands and persistence (D86), transposing instruments, articulations and
dynamics drawing (D86 reuses the renderer for those), percussion maps (drum notation per pitch), editing in the score.

## Evidence

[History and evidence](../Evidence/E06-Display-Quantisation-Probe.md).
