# D105 — Sample zoom in the arrangement · evidence

[Specification](../Specs/D105-Sample-Zoom.md)

## Evidence

2026-11-14, Debug build (`build-tracktion-matched`):

- `ProjectSessionTests --sample-zoom` (CTest `SampleZoomUI`) passes: zoom limit and Zoom In stop; a sample three
  hours in drawn within 0.5 px; line through ±0.8 samples with a dot on each at 16 px and none at 4 px; a one-sample
  click at about 100 samples per pixel within 3 px of a full-scale block's top (the D05 smooth outline rounds a lone
  apex by a pixel or two; the overview's 3-column max left it near 60 %); trim, move and scissors split land on whole
  samples, Alt leaves them free, a MIDI move keeps its grid; the view reaches both ends; a 3 000 000-px scroll and
  back keeps the beat under a fixed x. Full `ctest`: 32/32.
- A temporary pass stepping ×1.25 from the default zoom to the limit with a full window paint at each step (not
  kept) found coordinate assertions from the playhead and the locator band drawn billions of pixels off-screen; both
  now skip or clip off-band geometry, and the pass ran clean.
- Real-component snapshots: `UI/Library/snapshots/sample-zoom-dots.png`, `sample-zoom-peaks.png`,
  `sample-zoom-split.png`, matching the mockup's boards; the cut-point ring is intentionally not drawn.
- Implementation notes: the combined (non-split) area of a stereo file draws the channels' mean at sample depth;
  file readers are memory-mapped per file and reopened when the file changes; the arrangement fit view is now stored
  in whole-arrangement pixels (a double, written as an integer), readable by older builds for ordinary zooms.
- Manual acceptance: the composer tested the running app on 2026-11-14 and confirmed it works ("testato e
  funziona"). D105 is closed. An earlier relaunch had hung inside CoreAudio device creation before any window; that
  is unrelated to D105.
