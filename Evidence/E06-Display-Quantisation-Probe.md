# E06 — Display quantisation probe: history and evidence

## 2026-12-09 — Composer interview

- Rendering: our own renderer with Bravura (SMuFL), drawn in JUCE; no comparison with Verovio.
- Fixtures: the composer provides their own freely played MIDI sketches.
- Scope: only what D86 needs; MusicXML stays in D117.
- Same day the composer dropped E04 (one plugin instance shared by projects in several tabs): not needed for now.

## 2026-12-09 — Approval

The composer approved the spec as drafted: "Approvo".

## 2026-12-09 — First implementation (branch e06-score-probe, not committed)

- `Research/ScoreProbe`: transcription core, time-aligned layout from Bravura metadata, fixture loader, GUI with
  `--snapshot`. Bravura 1.482 pinned in `cmake/fetch-dependencies.sh`; `SCORE_PROBE=ON` added to CI.
- `ctest -R ScoreProbe` (local Release, `build-score`): all checks pass on strict cases and generated played sketches;
  transcribe + layout of a 64-bar generated sketch about 1 ms per zoom. Criteria 1–5 pass; 6 timed on the generated
  sketch only (no composer fixtures yet).
- Criterion 5 clarified: "distinct rhythmic values" grew towards Clean because absorbed rests lengthen notes; the
  check now measures the onset subdivision per beat and tuplets, which is monotonic.
- Snapshots looked at: generated sketch reads correctly (clefs, key, beams, ledger lines, ties). Fixed after review:
  played chords split into two voices by uneven releases, short rests after held chords, a tenth forced to the
  right hand.
- Open: composer fixtures (criteria 6 on real files, 7 and 8 on screen), Debug run, CI run.

## 2026-12-09 — Composer fixture: Moses.mid

- The composer added `fixtures/Moses.mid`: an orchestral cue, 53 tracks with notes, 960 PPQ, 4/4, key meta 0 minor.
  Mostly quantised in the DAW (sample-library programming), not a freely played piano sketch. The loader now gives one
  fixture per track (D86 writes one staff per track).
- Timing (Release): all 53 parts at 5 zooms, slowest transcribe + layout 0.66 ms (Harp, 362 notes). Criterion 6 passes.
- Found and fixed on snapshots:
  - Legato lines programmed with each note a sixteenth into the next (PV solo cello, exact ends) were written as two
    voices of tied fragments. A legato overlap is now cut where the next note starts, exact or not (criterion 1 states
    this exception; new `legato` check).
  - A narrow melodic part (cello, F3–F4) got a grand staff. The clef is now the one with fewer ledger lines; a grand
    staff only above one ledger line a note on average.
  - Releases alone produced a triplet (harp). A tuplet now needs two onsets in the beat.
- Still weak: rolled harp chords (staggered entries held to one release) read as two voices with ties; an ambiguous
  held note under a legato line goes to voice 2 at the default slider (Clean resolves it).
- `ctest -R ScoreProbe`: passes in Release (`build-score`) and Debug -O1 (`build-score-debug`).
- Open: criterion 8 needs a freely played piano sketch; criteria 7–8 on screen by the composer; CI run.

## 2026-12-09 — Composer feedback on screen (Moses.mid)

Answers (Italian, summarised):
- Synth bass and PS vls leg read well.
- Harp: legato handled badly (rolled chords held to one release).
- Harpsichord: it is a keyboard part, so a bass line and a soprano line (grand staff).
- PS whisper sus from bar 8, and PS tremolo ens: long notes held from earlier bars and overlaps are lost, the chord
  disappears.
- SSO vla perf: violas, so never a bass + treble grand staff.
- Very high notes (piccolo) are cut off at the lane's top: use an ottava line above a threshold.
- Rhythmic tracks (Boom): a rhythmic staff, not pitched notes; add it to the staff choices.

Changes after this feedback:
- Held notes: `sliceHeld` writes a texture two voices cannot hold as one voice of chords with tied held notes.
  PS whisper sus bars 7–11 and PS tremolo ens now keep every note; harp rolled chords read as one voice.
- Clefs: alto, tenor and a one-line rhythmic staff (percussion clef) added to the choices. Automatic clef is treble
  or bass; an automatic alto clef was tried and dropped (it also caught cello, horns and trombones). Grand staff only
  for a keyboard texture with notes on both sides of middle C: Harpsichord, Harp and PS whisper sus get it; violas
  and Harp gliss no longer do.
- Ottava: 8va / 15ma / 8vb lines (SMuFL ottavaAlta, quindicesimaAlta, ottavaBassaVb); the lane grows to the
  highest and lowest written note. Piccolo bars 93–98 read under 15ma, then 8va.
- New checks `heldNotes` and `ottava`. `ctest -R ScoreProbe` passes in Release and Debug -O1; slowest part 1.37 ms.
- Harpsichord bar 45 (composer): a quarter rest of the lower voice sat on the low A of the upper voice. Causes: the
  A went to the upper voice although the lower one carried the bass line; rests had a fixed offset. Now a free
  lower voice keeps the notes nearer its own pitch, a bar whose upper voice only rests is one voice, and rests of a
  second voice move clear of the other voice's notes.

## 2026-12-09 — Tuplets and note values

Composer's answers: recognise tuplets across two beats (quarter-note triplets), quintuplets and septuplets, keeping
what exists; smallest value 1/4 to 1/64; one Tuplets switch, Clean/Faithful deciding how readily they appear.

Implementation:
- Ticks per quarter 960 → 6720 (2^6 · 3 · 5 · 7), so septuplets and 64ths land on whole ticks.
- Grids carry their ratio (`subdivisions` in the time of `normal`) and span: quintuplets (5:4, complexity 4.0),
  septuplets (7:4, 5.0), 64ths (4.0); two-beat quarter-note triplets (2.0) and four-beat half-note triplets (2.2)
  replace the beats' own grids where they fit better (exact input: lower total complexity).
- Short-note removal is measured against a septuplet of the smallest value when tuplets are on.
- Monotonic check: the onset-grid metric now knows the new grids (a beat off every grid counts 6).
- New strict cases (exact round trip at every slider position): quarter- and half-note triplets, quintuplet and
  septuplet sixteenths, 64th notes. `ctest -R ScoreProbe` passes in Release and Debug -O1; slowest part 1.27 ms.
- Snapshot of a generated file: brackets 3 over the half note and over the bar, 5, 7 and 6 beamed under one beat.

## 2026-12-09 — Acceptance

- Composer, on screen, after the tuplet and value changes (test files with quarter- and half-note triplets,
  quintuplets, septuplets, sextuplets and 64ths, and the Moses parts): "provato, tutto ok". Criteria 7 and 8 met on
  the composer's fixture (Moses.mid, all parts); a freely played piano sketch was suggested but is not required by
  the spec.
- Criteria 1–6: `ctest -R ScoreProbe` passes in Release (`build-score`) and Debug -O1 (`build-score-debug`).
- Open: the CI run on the branch before the merge.
- CI: `gh workflow run CI --ref e06-score-probe`, run 48356271911, success on 2e2882a (with `-DSCORE_PROBE=ON`).
  Moses.mid stays local (git-ignored; the repository is public); CI times the generated sketch instead.
