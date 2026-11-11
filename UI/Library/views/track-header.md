---
name: Track header
kind: view
kit: composer::style::layoutTrackHeader, paintTrackHeader, paintFolderHeader, paintGroupRail, HeaderDensity
status: mixed
source: [Source/Arrangement.cpp (Controls::resized, ~line 289)]
components: [mute-solo, track-state-button, chip, automation-mode-chip, slot-button, level-meter, hierarchy-rail, text-field, selection-edge]
snapshot: pending (reference Specs/Assets/D66/arrangement-compact-header.png)
---

# Track header

## Purpose
The fixed left column of every arrangement row: identity and the controls of track, folder, bus,
FX return and master rows. It stays fixed during horizontal scroll.

## Anatomy
- 4-pixel track-colour stripe at the left (3-pixel `stripe` on folders), then the hierarchy gutter
  with one [rail](../components/hierarchy-rail.md) per enclosing folder; nested rows step right
  12 pixels per depth as a whole.
- Name ([inline rename](../components/text-field.md) on double-click), 13 px at full density,
  11 px compact. Folder rows add a chevron and folder glyph, name on the top line, subtitle under it.
- Controls, right to left before the meter: overflow "…", Solo, Mute (MONO on master), the
  automation mode chip, T n, A n, ◆N; record arm, monitor and inline-notes buttons at the left under
  the name on tall rows. Input, Output and FX route slots on wide or large rows.
- A 9-pixel stereo [level meter](../components/level-meter.md) fixed at the right edge, full height.
- Selected: `field` with the [selection edge](../components/selection-edge.md); never a colour wash.

## Density
`HeaderDensity`: at 30 pixels and above, controls are 20-pixel targets with 13-px names; below 30,
16-pixel targets with 11-px names. Below `minimumHeaderWidth` 160 the controls go to an accessible
overflow rather than overlapping the name. Folder rows use the track row heights (`folderHeight` 24
is only the floor).

## Rules
- Controls occupy fixed columns, so they line up down the whole track list.
- Controls that do not fit leave for the overflow and the track menu, which offer the same commands.
- Every channel header carries the meter; controls always sit left of it.

## Current state and UI10.5
Today `Arrangement.cpp` places controls with hand-written coordinates (large rows from 70 px, wide
from 400 px, chips added if room remains), and the kit's `layoutTrackHeader` is unused. Result: the
columns shift between row heights and widths. UI10.5 moves the layout into the kit as fixed
right-aligned columns on one baseline with a priority order per row kind; the approved board defines
the order and priorities.
