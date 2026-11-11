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

Approved (2026-11-11): controls on the first line, right to left before the meter: … (22), S, M
(22 each; MONO on master spans the arm and monitor columns), monitor, arm (22 each, tracks that take
input), automation mode (58), A n (32), T n (30), ◆N (30), inline notes (22). A column exists for the
whole list when any visible row uses it. As the header narrows, columns leave for the overflow from
the end of that order: mode and A n need 300 px, T n 360, ◆N 400, notes 440; the name never falls
under 72 px. Compact rows (< 30) keep the same column centres with 16-pixel targets; large rows
(≥ 70) add the route slots on a second line. Folders show M, S and A n only.
