---
name: Tool row
kind: view
kit: ToolButton, Icon
status: mixed
source: [Source/MainComponent.cpp]
components: [tool-button, menu-button, scroll-zoom-bars]
snapshot: snapshots/tool-row.png
---

# Tool row

The 28-pixel row above the arrangement and above the piano roll. Left: Select, Draw, Paint, Erase,
Shape (sine glyph, `peacock` while armed) and the "Shape: Sine · Grid ▾" menu button. Then the snap
controls: the arrangement shows the project grid after a `secondary` "Snap" label; the roll its value
and feel boxes. Right end: `fitWidth` and `fitHeight` glyphs (lit `accent` while pressing again
returns to the previous view); in the lower panel also the close glyph. Arrangement and roll tool
states are independent; both rows keep the same order.

**Heights** (composer, 2026-11-12): every bodied control of a tool row — menu buttons, combo boxes,
toggle and text buttons, chips, fields, the readout well — is `metrics::controlHeight` (24) tall,
centred in the 28-pixel row; only the tool, fit and close glyphs keep their 28-pixel `toolTarget`
square. The piano roll's row: tools, the Shape menu, a 1-pixel `divider`, SCALE and CHORD TONES, then
the snap, length and legato controls; the Selection readout sits right before the fits.
