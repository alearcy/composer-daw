---
name: Level meter
kind: component
kit: composer::style::paintLevelMeter, LevelMeterState
status: kit
tokens: [field, divider, accent, danger, secondary]
used-in: [track-header, channel-strip, mixer]
snapshot: pending
---

# Level meter

## Purpose
Post-fader level: peak, hold tick and a clipped flag.

## Anatomy
An outlined stereo bar; the host supplies the facts, the kit paints them.

## Metrics
9 pixels wide at the right edge of every channel header, full row height; 14 in mixer strips beside
the fader, on the fader's own law (0 dB on the cap meets 0 dB on the meter).

## Behaviour
Smoothing, hold timing and dB conversion stay with the host on the message thread. A clip latches
until clicked.
