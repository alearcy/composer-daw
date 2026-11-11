---
name: Slot button
kind: component
kit: composer::style::SlotButton, setSidechainOutline
status: kit
source: [Source/ChannelStrip.cpp, Source/Mixer.cpp] (callers)
tokens: [field, peacock, text, disabled, sidechain, accent, controlEdge]
used-in: [channel-strip, mixer]
snapshot: snapshots/shared-controls.png
---

# Slot button

## Purpose
One instrument, insert or send slot: shows what is loaded and opens it.

## Anatomy
A full-width row: `field` when empty, `peacock` when loaded (label `foregroundFor`), `disabled`
label when bypassed. A [power button](power-button.md) at its right end. A plugin hearing a
sidechain adds a 1.5-pixel `sidechain` outline (`setSidechainOutline`), tooltip naming the sources.
The instrument slot of a MIDI track is labelled **Plugin**. A loaded plugin may add a `secondary`
"Latency: n smp / x ms" row under it (inspector only).

## Metrics
26 high in the channel strip, 20 in mixer strips.

## Behaviour
Left click opens the plugin editor (or the picker when empty); right click opens the slot menu
(`onMenu`). Drag and drop reorders and accepts browser drops (2-pixel `accent` bar where it lands).
An empty send "+" keeps the upper send row, disabled, so sends read apart from inserts.

Labels take the text colour the host sets on the button (`textColourOffId`): a bypassed slot sets `disabled`. The kit `LookAndFeel` honours a button's own text colour since UI10.3.

Raised (UI10 Fix 7): a body 2 px shorter than its bounds with a 1-pixel top light and a soft 2-pixel shadow under it (`paintControlBody`, `ControlDepth::raised`); hover adds the `controlEdge` edge; lit or pressed keeps the body and shadow and drops the top light; disabled is flat `panel` with a `divider` edge. See control depth in [foundations](../foundations.md).
