---
name: Selection edge
kind: component
kit: composer::style::paintChannelBackground (selected), shared edge in rows
status: kit
tokens: [panel, field, accent]
used-in: [track-header, mixer, channel-strip, list-row, fx-rack, settings]
snapshot: snapshots/kit-gallery.png
---

# Selection edge

The one cue for a selected header, strip, row, macro or node: a 1.5-pixel `accent` edge at 80 %
alpha drawn inside the bounds. Headers and strips keep their `panel` surface, because they carry
`field` controls (slots, chips, buttons) that a `field` fill would swallow; plain list rows, which
hold only text, add the `field` fill. Role accents stay at 10 %. A track colour never
washes the background (`trackWashAlpha` is reserved for parts and stripes, not headers or strips).
