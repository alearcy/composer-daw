---
name: Selection edge
kind: component
kit: composer::style::paintChannelBackground (selected), shared edge in rows
status: kit
tokens: [field, accent]
used-in: [track-header, mixer, channel-strip, list-row, fx-rack, settings]
snapshot: pending
---

# Selection edge

The one cue for a selected header, strip, row, macro or node: a `field` fill plus a 1.5-pixel
`accent` edge at 80 % alpha drawn inside the bounds. Role accents stay at 10 %. A track colour never
washes the background (`trackWashAlpha` is reserved for parts and stripes, not headers or strips).
