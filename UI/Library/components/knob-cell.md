---
name: Knob cell
kind: component
kit: none yet
status: app-local
source: [Source/PinnedMacros.h (Cell), Source/RackEditor.cpp (MacroCell, node knobs), Source/ChannelStrip.cpp, Source/Mixer.cpp]
tokens: [text, secondary]
used-in: [fx-rack, track-lanes, mixer, channel-strip]
snapshot: pending
---

# Knob cell

## Purpose
The one way a knob is shown with its meaning: knob, then caption, then value, stacked.

## Anatomy
A [knob](knob.md); under it the caption (11 px `text`) and under that the value with its unit
(10 px `secondary`). A toggle or hold button can replace the knob in macro cells.

## Metrics
Fixed pitch 52 pixels (56 for dB and ms values); pinned macro cells 56 × 64; rows 8 pixels apart.

## Behaviour
Double-click the value line to type a value (a [text field](text-field.md) in place). Values read in
the parameter's units; a macro mapping several parameters reads as a percentage.

## Do / Don't
- Don't put the caption beside the knob or the value beside the caption.
- Open issue (UI10.4): channel strip and mixer show pan/width/trim as knob + value only; four
  implementations become one kit `KnobCell`.

## Plan
The shared cell moves into the kit with the one channel-strip section model of UI10.4, where the inspector and the mixer first share it; rack and macro cells adopt it afterwards.
