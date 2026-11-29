# D91 — Visible zoom controls: fit buttons, scroll-bar zoom buttons, modifier-wheel zoom

## Status

Specified 2026-10-30 from the composer interview; implemented 2026-10-30; accepted by the composer 2026-10-30. Extends [D48](D48-Fit-To-View.md) (fit and zoom
commands, toggle back, saved zoom).

## Requirement (composer interview, 2026-10-30)

1. **Fit buttons.** Each surface shows its two fits as glyph buttons (kit icons: horizontal and
   vertical fit arrows) at the right end of its tool row: the arrangement's own tool row, and the
   MIDI editor toolbar. A button is lit (accent) while its fit is active, i.e. while pressing it
   again would return to the previous view; it goes dark as soon as zoom, scroll, heights or the
   window size change. A click runs the fit on that surface whatever has keyboard focus.
2. **Scroll-bar zoom buttons.** Both surfaces draw their own scroll bars, always visible. The
   horizontal bar ends with − and + (horizontal zoom out/in) at its right; the vertical bar ends
   with − and + (vertical zoom out/in) at its bottom, stacked vertically. Buttons are 14-pixel cells with
   8-pixel glyphs, 3 pixels apart from each other and from the bar's end. The bottom-right corner
   between them stays empty.
3. **Vertical zoom.** Piano roll: row height ×1.25 / ÷1.25 (at least one pixel per step), 6–24 px,
   keeping the pitch at the centre (or under the pointer for the wheel). Arrangement: every track
   height ×1.25 / ÷1.25, clamped 24–320 px, proportions kept, one undo step per step.
4. **Modifier wheel.** ⌘+wheel zooms horizontally and ⌘⇧+wheel vertically, on both surfaces,
   anchored at the pointer. Plain and ⇧ wheel keep scrolling.
5. **Old buttons.** The MIDI editor toolbar loses its "Zoom − +" pair; its zoom lives in the
   scroll bars.

## Commands

Four new registry actions (Actions list, Commands search, View menu, assignable keys, live
bindings in tooltips): **Zoom arrangement vertically in / out** and **Zoom piano roll vertically
in / out**, defaults ⌘⇧= / ⌘⇧− on both surfaces, enabled on the focused surface like D48. The
buttons call the same surface methods as the commands, without the focus condition.

## Edge cases

- A vertical zoom step that changes nothing (already at the limit) adds no undo step.
- Wheel zoom accumulates small trackpad deltas into steps; each arrangement vertical step is its
  own undo step.

## Evidence

[History and evidence](../Evidence/D91-Zoom-Controls.md).
