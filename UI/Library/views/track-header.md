---
name: Track header
kind: view
kit: composer::style::layoutHeaderControls, HeaderColumns, HeaderSlot, HeaderRowKind, paintGroupRail
status: mixed
source: [Source/Arrangement.cpp (Controls::resized, ~line 289)]
components: [mute-solo, track-state-button, chip, automation-mode-chip, slot-button, level-meter, hierarchy-rail, text-field, selection-edge]
snapshot: snapshots/track-header.png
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
- Selected: `panel` with the [selection edge](../components/selection-edge.md); never a colour wash.

## Density
`HeaderDensity`: at 30 pixels and above, controls are 20-pixel targets with 13-px names; below 30,
16-pixel targets with 11-px names. Below `minimumHeaderWidth` 160 the controls go to an accessible
overflow rather than overlapping the name. Folder rows use the track row heights (`folderHeight` 24
is only the floor).

## Rules
- Controls occupy fixed columns, so they line up down the whole track list.
- Controls that do not fit leave for the overflow and the track menu, which offer the same commands.
- Every channel header carries the meter; controls always sit left of it.

## Layout (UI10.5)
`layoutHeaderControls` places every control on the name line in fixed right-aligned columns, right
to left before the meter: … (22), S, M (22 each), monitor, arm (22 each), automation mode (58), A n
(32), T n (30), ◆N (30), inline notes (22), 2 pixels apart. The arrangement computes the list's
`HeaderColumns` once (arm and notes if any track takes input, T n if any has two takes, ◆N if any pins
macros) and every row keeps those columns, so a row without a control leaves its column empty.
Columns leave whole from the end of the order as the list's header narrows (mode and A n from 300,
T n 360, ◆N 400, notes 440) while the name keeps 72 pixels; nested rows use the list's width, so the
indent never removes a column. Targets are 20 pixels on every D18 height, centred on the name line
(the name line is 22 pixels on rows of 70 and taller, the whole row otherwise). Large rows add the
route slots (In, Out, FX) on a second line. Folders show M, S and A n; routing rows no arm, monitor,
notes or T n; the master shows MONO across the arm and monitor columns, M, the mode and A n. The
default header column is 320 pixels (user decision, 2026-11-11). Hidden controls stay in the
overflow and the track menu as the same commands.
