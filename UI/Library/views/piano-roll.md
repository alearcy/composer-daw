---
name: Piano roll
kind: view
kit: paintKeybed, keybedKeyBounds, paintPitchRows, pitchRowBounds, paintRollGrid, paintRollRuler, paintPlayhead, paintNote
status: mixed
source: [Source/PianoRoll.cpp, Source/PianoRoll.h]
components: [note, range-overlay, shadows, scroll-zoom-bars]
views: [timeline-rulers, controller-lanes, articulation-band, tool-row]
snapshot: snapshots/piano-roll.png
---

# Piano roll

The product's core surface.

## Anatomy
- **Parts column** (with more than one open part): 160 wide (100–320, hideable), 26-pixel rows with
  a 3-pixel stripe, a visibility mark (dot shown, ring ghost, dash hidden), part and track name;
  active row a 35 % selection fill.
- **Keybed**, 56 wide: a real piano — seven equal white keys per octave (12/7 rows each, the C key
  closing on the bottom of the C row), black keys 1.25 rows tall and 57 % wide. Names on C keys only.
  A sounding key lights in the track colour; the pointer's pitch gets a weaker `accent` fill. The
  keybed auditions on the selected track's instrument, left edge loudest, right edge softest.
  Inline (D49) keybeds are 20 wide with `compactLabels`.
- **Grid**: rows carry the pitch class (white-key rows lighter, black-key rows on `canvas`); seals at
  E–F and B–C, the B–C one darker as the only octave rule. Pitch rows 12 by default (6–24).
- **Notes**: see [note](../components/note.md). The selected part's end is a vertical line with a
  ruler grip (snap, Alt free, `accent` while dragged; refuses to cut notes).
- [Rulers](timeline-rulers.md) above, [articulation band](articulation-band.md) between the locators
  and the grid, [controller lanes](controller-lanes.md) below.

## Rules
Host owns zoom, scroll and quantization; the kit paints. Several open parts keep their colours,
non-active at 70 %, ghosts at 22 % never hit-tested.
