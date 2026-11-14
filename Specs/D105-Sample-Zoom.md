# D105 — Sample zoom in the arrangement

Status: approved 2026-11-14 (composer interview; spec "Approve, make the mockup", mockup "Approve everything"). Extends D05 (audio parts and their waveform,
"Refinement: waveform loading and zoom speed") and D48 (arrangement zoom). Mockup (Claude Design, approved
2026-11-14): https://claude.ai/artifact/AcwED72hqk1mM1NRAivNJ2 — "Waveform by zoom depth" and "Cut on a zero
crossing at sample depth".

The composer zooms the arrangement down to single samples, to see and cut audio on a zero crossing without
leaving the timeline. Today the arrangement stops at 120 px per beat (about 200 samples per pixel at 48 kHz,
120 bpm), and the waveform comes from an overview of one point per 256 samples, so it cannot show samples.

## Behaviour

- **Depth.** The arrangement's horizontal zoom (⌘-wheel, the − / + at the scroll bar, Zoom In / Out commands)
  reaches 384 000 px per beat: 16 px per sample at 48 kHz and 120 bpm (8 px at 60 bpm, 32 px at 240 bpm).
  The minimum (2 px per beat) and every other zoom behaviour (anchor under the pointer, fit width, saved view
  state) are unchanged. The piano roll's zoom is unchanged.
- **Waveform by depth**, in every audio part, with gain, waveform zoom, reverse, channel halves, fades, the trim
  preview and the D05 smooth look kept:
  - from 256 samples per pixel up: the saved overview, as now;
  - from 1 to 256 samples per pixel: the same filled shape, its column peaks read from the file itself, so
    transients stay exact as the zoom grows;
  - below 1 sample per pixel: a line through the samples in the waveform ink, with a dot on each sample once
    samples are at least 6 px apart. A hairline marks the zero level. Look and sizes follow the approved mockup.
- **Snap at sample depth.** Once one sample is at least 2 px wide, audio part edits (move, left and right trim,
  split, slip, fade and crossfade handles, edge stretch) land on whole samples of the project's sample clock
  instead of grid lines that are coarser than that; Alt still frees the drag and the D104 Shift snap still goes to
  the grid. MIDI parts and notes keep their grid.
- **Readout.** At sample depth the existing split, trim and move readouts add the sample number on the project
  clock ("Split · 1:23.6438 · sample 4 013 701"), as in the mockup's second board.
- **Ruler.** Each ruler row keeps the format the composer chose (Bars, Timecode, Time, Samples). Labels refine
  as space allows: Bars down to beats, sixteenths and ticks; Time down to milliseconds and tenths of a
  millisecond; Timecode down to frames and subframes; Samples in 1–2–5 steps down to single samples.
- **Everything on the axis** (grid, parts, inline notes, automation, tempo, markers, chords, arrangement blocks,
  locators, playhead, recording take, drop ghosts, readouts, tooltips, hit testing) stays exact at every depth and
  every position in a long project: at the end of a 3-hour timeline as at its start.
- **Scroll bar.** The horizontal bar always spans the whole arrangement and scrolls it smoothly at every depth.

## Design

- **Bounded axis window.** The timeline component keeps its viewport, its sticky header and label column, but its
  width is capped (4 194 304 px, where float positions stay exact to well under a pixel). Content x is
  `labelWidth + (beat − originBeat) × scale`; `originBeat` is 0 while the whole arrangement fits, as today. When it
  does not fit, the window covers the region around the view and moves (origin re-anchored, view position shifted
  by the same pixels, one refresh) when the view comes within a page of its edge. Every beat↔x conversion in the
  arrangement and its lanes goes through the one origin.
- **The scroll bar's range** comes from the arrangement (full length and position in whole-arrangement pixels),
  not from the window, through `ZoomScrollBars`.
- **Samples from the file.** Below the overview's resolution the arrangement reads the visible range only, from a
  cached reader per file (memory-mapped: imported media is WAV/AIFF, D05), on the message thread. Nothing touches
  the audio thread or the playback graph.

## Invariants

- Tracktion model and undo; no new persistent property; projects open unchanged (a zoom saved deeper than an
  older build allows is clamped by it, as now).
- Playback, sample accuracy and routing are untouched: only drawing, hit testing and edit snapping change.
- Commands, shortcuts and their availability are unchanged (Zoom In stops at the new limit).

## Acceptance

Automatic:

- Zoom stops at 384 000 px per beat; at that depth `timelineX` of a beat near the end of a 3-hour project is
  within 0.5 px of its exact value, and a part edge and its waveform's first sample are drawn at the same x.
- At 16 px per sample the waveform's line passes through each sample of a known file (pixel check on a
  snapshot); dots appear at ≥ 6 px apart and not below.
- Between 1 and 256 samples per pixel, a one-sample click in a silent file is drawn at full height.
- At sample depth a split, a trim and a move of an audio part land on whole samples; with Alt they do not; a MIDI
  part move still snaps to its grid.
- The horizontal scroll bar reaches both ends of a long project at full depth; scrolling across a window move
  keeps the beat under a fixed x unchanged.
- Full `ctest` suite passes.

Manual (composer): ⌘-wheel from the whole project down to samples and back is continuous; cutting on a zero
crossing at sample depth sounds click-free.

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
