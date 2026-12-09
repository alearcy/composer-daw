# Score probe (E06)

Spec: [E06 — Probe: display quantisation and score rendering](../../Specs/E06-Display-Quantisation-Probe.md).

Configure with `-DSCORE_PROBE=ON` (after `cmake/fetch-dependencies.sh`), then:

- `ScoreProbe --gui` (or no arguments): piano roll and score lane for a fixture or any MIDI file (Open MIDI...).
- `ScoreProbe --snapshot <fixture|file.mid> <out.png> [faithful 0..1] [pixels per quarter] [clef 1..7]`.
- `ctest -R ScoreProbe`: the automated acceptance checks.

`ScoreTranscription` (MIDI notes, meter, key → written events) is plain C++ for D86 and D117 to reuse; `ScoreLayout`
places SMuFL glyphs on a time-aligned staff.

Fixtures: the composer's MIDI files go in `fixtures/` (one fixture per track with notes; an optional sidecar `.json`
sets meter and key). They are git-ignored, as the repository is public.

## Bravura

The music font is [Bravura](https://github.com/steinbergmedia/bravura) by Steinberg Media Technologies, pinned in
`cmake/fetch-dependencies.sh` (tag bravura-1.482). It is licensed under the SIL Open Font License 1.1
(`.dependencies/bravura/redist/OFL.txt`); its metadata `Bravura.json` gives the glyph boxes, anchors and engraving
defaults the layout uses.
