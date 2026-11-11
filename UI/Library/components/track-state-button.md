---
name: Track state button
kind: component
kit: none yet
status: app-local
source: [Source/TrackStateButton.h (TrackStateButton)]
tokens: [panel, field, oxblood, accent, text]
used-in: [track-header, channel-strip, mixer]
snapshot: pending
---

# Track state button

Reference images: `Specs/Assets/D19/record-reference.png`, `monitor-reference.png`.

## Purpose
Record arm, MIDI monitor and (D49) inline note editing, identical on every surface.

## Anatomy
A rounded 3-pixel tile with a glyph: record ring (dot when armed, square while a take records),
monitor glyph, three staggered note bars. Armed record fills `oxblood`; monitor and notes fill
`accent` when on. Off: `panel`, `field` on hover.

## Metrics
22 × 20 in headers and the channel strip name row.

## Do / Don't
- Open issue (UI10.2): the filled on-state makes arm and monitor read as lamps, against the rule that
  only mute and solo are lamps. The board decides glyph-only versus filled.
