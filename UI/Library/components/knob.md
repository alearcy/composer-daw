---
name: Knob
kind: component
kit: composer::style::LookAndFeel::drawRotarySlider
status: kit
tokens: [cap, capDark, accent, panel, field]
used-in: [channel-strip, mixer, fx-rack, knob-cell]
snapshot: pending
---

# Knob

## Purpose
Rotary values: trim, pan, send level, node parameters, macros.

## Anatomy
A satin cap body with a pointer and a value arc over its sweep, with a short contained shadow. On a
node (a `field` surface) the body takes the darker `panel`; elsewhere `field`.

## Metrics
34 pixels in mixer strips, macros and nodes; 44 in the channel strip; 20 for mixer send levels.

## States
Mapped to a macro: solid accent edge and an accent arc over the mapped range; map mode: dashed accent
edge. Modulated: base value stays, a 2-pixel `capDark` arc shows the swing with a `text` dot at the
live value, and a [~ chip](chip.md) sits in the sweep's gap.

## Behaviour
Vertical/horizontal drag; double-click and Option-click reset to the default. No value popup or
tooltip repeating the value while it turns: the value lives in the [knob cell](knob-cell.md).

## Do / Don't
- Pan knobs are quieter than faders. Width is its own [width knob](width-knob.md).
