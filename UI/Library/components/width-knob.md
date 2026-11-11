---
name: Width knob
kind: component
kit: composer::style::paintWidthKnob; app ChannelStrip::WidthKnob
status: mixed
source: [Source/ChannelStrip.h]
tokens: [cap, accent, capDark]
used-in: [channel-strip, mixer]
snapshot: pending
---

# Width knob

## Purpose
Stereo width, drawn as what it does.

## Anatomy
No pointer: a fan of sound from below the centre, one upright ray at mono, open to 60 degrees each
side at full width, with two wavefronts across it.

## Behaviour
The fan glides to a new value (vblank easing) instead of jumping. Reset on double-click. The master
has no width knob.
