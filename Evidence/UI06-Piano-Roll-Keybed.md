# UI06 — Piano-key keybed with sounding keys · evidence

[Specification](../Specs/UI06-Piano-Roll-Keybed.md)

## Validation

2026-10-27, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

Automatic evidence:

- `cmake --build build-style-kit` and `ctest --test-dir build-style-kit --output-on-failure`: 1/1
  passed, including new checks for the light white-key deck, recessed black-key rows, sounding white
  and black keys taking the supplied colour while keeping their geometry, and `C`-only names
  (two white-key rows differing only by pitch class differ only by their label).
- `cmake --build build-tracktion-matched` and `ctest --test-dir build-tracktion-matched
  --output-on-failure`: 4/4 passed, including a rendered `PianoRoll` check that samples a white key
  row (`B4` → `capLight`) and a recessed key row (`A#4` → `background`) at the initial scroll.
- Native gallery render `build-style-kit/ComposerStylePreview.png` (1200 × 1210) inspected: `C5` and
  `C4` are the only names, one white key and one black key are lit, and the recessed keys keep their
  edges.

Not claimed:

- No live MIDI input, transport playback or listening check was performed here: the key lights for
  live input and for playback need the composer's own hardware and ear. The MIDI-thread listener path
  is verified by build, not by a captured incoming note.
- No GUI gesture, VoiceOver, hardware, real-time/PDC or Windows check.

## Follow-up — 2026-10-27: real keyboard geometry

The first delivery stacked one full-width white strip per semitone, so the keys read as sequential
rows instead of a keyboard. Corrected per the composer's reference: `paintKeybed` now derives each
white key from `whiteTop`/`whiteBottom` (the middle of the surrounding black rows, full row edges at
`E–F` and `B–C`), paints the white deck once, then the recessed black keys on top, and centres each
`C` name inside its own white key.

Validating that on the native gallery render exposed a second defect: the painter used absolute
`x = 0` for the key fills, key bodies, edges and labels, so any keybed whose rectangle was not at the
graphics origin (the gallery passes `x = 20`) drew every key shifted left — black keys came out a
third of their width with the boundary lines starting inside them. Fixed by deriving `left` from
`area.getX()`, with a new regression check that renders an offset keybed and samples both a black key
and the exposed deck.

User acceptance, 2026-10-27: "perfetto, chiudi il task" — the composer accepted the piano keybed, the
`C`-only names and the sounding-key lights in the running app, after first correcting the key
geometry and the offset bug. This is the composer's own evidence for the visual and musical result;
it does not change the automated limits below.

Re-validated: kit 1/1 and app 4/4 pass with the new geometry and the offset check, and both native
renders were inspected — the gallery keybed and the rendered `PianoRoll` keybed show black keys
straddling white-key boundaries with `C5`/`C4` as the only names and the sounding keys lit.

## Follow-up — 2026-10-28: piano geometry and pitch-class rows

The composer reported the defect twice. First with a keybed screenshot: "il pianoforte ha i tasti
bianchi non omogenei, non tutti sono grandi uguali. Fai tasti neri e bianchi della stessa dimensione
così da fittare con la griglia dell'editor." A one-key-per-row strip answered that literally and was
rejected with the real requirement, plus a REAPER reference screenshot: "le geometrie devono essere
come quelle di un pianoforte... inoltre nell'editor le righe della griglia sono scure per i tasti
neri e chiare per i tasti bianchi."

The UI06 geometry was the defect: a white key ran from the middle of the black key above it to the
middle of the black key below it, so `E` and `B` were 1.5 rows tall and their neighbours 1 row — uneven
white keys, and a keybed drifting away from the rows.

Reference, measured on the supplied REAPER screenshot (12-pixel rows, 145-pixel keybed): white keys
20–21 px (12 rows / 7, uniform within one pixel), seven per octave, deck anchored so the `C` key
closes on the `C` row's bottom edge; black keys 15 px (1.25 rows), 57% of the column wide, each
centred on its own semitone row; black-key rows `54` and white-key rows `61` against a `143` deck and
`33` black keys, with a 1-pixel seal where two white rows meet at `E–F` and the louder one at `B–C`.
`REAPER.app` also carries `piano_white_key`, `piano_black_key` and "MIDI piano key color (naturals
background, sharps/flats text)" — strings only, read statically.

Design decision, now the contract in [`UI/DESIGN.md`](../UI/Library/README.md): the keybed is a **real piano
keyboard** — seven equal white keys per octave (12/7 rows each) anchored on the `C` row, black keys
1.25 rows tall and 57% of the column wide, centred on their semitone row — and, because a piano key
cannot follow the semitones, the **rows carry the pitch class**: a white key's row is the lighter
surface, a black key's row stays on the canvas. That is the alignment cue the composer reads, so it
must read at a glance. UI06's invariants stand otherwise: a lit key keeps its geometry, only `C` keys
carry a name, and the kit paints from its rectangle's own left edge.

Scope: `keybedKeyBounds` (new, the single key geometry), `paintKeybed` (piano deck plus snapped black
keys), `paintPitchRows` (pitch-class tint with the `E–F` seal and the darker `B–C` octave seal),
`Source/PianoRoll.cpp` (its own row painting replaced by the kit painter, which also fixed the
inverted tint: black-key rows had been the lighter surface), and the rewritten kit and app checks.
Out of scope: keybed click-to-audition, keybed zoom, per-channel or MPE key colours, and the width of
the keybed column.

Validation, 2026-10-28, Debug build with the paired `.dependencies/tracktion_engine/modules/juce`
checkout:

- `ctest --test-dir build-style-kit --output-on-failure`: 1/1 passed. The keybed checks prove seven
  white keys per octave at 144/7 rows that share an edge, the deck anchored on the `C` row and one
  octave tall, black keys 1.25 rows tall and 57% wide centred on their row, a light deck with one line
  per white-key edge, dark narrow black keys, sounding keys keeping their geometry, an offset area
  honoured, `C`-only names, and the row tint with both white-row pairs sealed and the `B–C`
  line darker than the `E–F` one.
- `ctest --test-dir build-tracktion-matched --output-on-failure`: 4/4 passed. The rendered `PianoRoll`
  check proves the same geometry on the live keybed column at 18-pixel rows, samples a black key, a
  white key's exposed band and the deck beside the black keys, and requires the editor rows to be
  canvas for a black key and lighter for a white key.
- Renders inspected: the native gallery and a rendered `PianoRoll` at 18-pixel rows — equal white
  keys, `C5`/`C4` as the only names, and alternating dark and light rows in the editor.

Correction after the first piano delivery: "la riga l'hai messa appoggiata al C#, mentre invece deve
essere a metà tra B e C" — the octave seal had been drawn on the top edge of the `C` row, which is the
`C#–C` edge. Both seals now sit on the top edge of the *lower* row of their pair (`E` for `F–E`, `B`
for `C–B`), which puts the octave line exactly where the keybed's `C` key closes, and the checks
require the `C#–C` edge to stay unsealed.

Not claimed: no GUI gesture, VoiceOver, live-MIDI, playback-timing, listening, hardware,
real-time/PDC or Windows check, and REAPER's geometry was measured from one screenshot at one zoom
level. The composer's acceptance of the running app is separate evidence and is not recorded here yet.
