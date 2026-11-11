---
name: Channel strip
kind: view
kit: paintChannelBackground, paintLevelMeter, inspectorWidth
status: mixed
source: [Source/ChannelStrip.cpp, Source/ChannelStrip.h]
components: [slot-button, power-button, tap-button, knob, width-knob, fader, level-meter, mute-solo, track-state-button, automation-mode-chip, menu-button, text-field, caption-and-heading]
snapshot: pending (reference Specs/Assets/D25/)
---

# Channel strip

## Purpose
The selected channel's full strip in the left drawer (`inspectorWidth` 208), one scrolling column.

## Anatomy today (top to bottom)
Name row (with arm and monitor), INPUT (MIDI/audio source, Record mode row "Global (Merge) ▾"),
TRIM, INSERTS (Plugin slot for MIDI tracks, then inserts with power and latency rows, "+ effect"),
SENDS (placement glyph, name, level knob, value), Automation and Lanes rows, TIMING (chain latency,
PDC wait, offset field), PAN / WIDTH, Mute / Solo (Mono on master), OUTPUT, fader with meter.
Section headings are 11-px uppercase `secondary`; sections are separated by spacing only.

## Rules
- Neutral surface: no stripe, no colour wash; the [selection edge](../components/selection-edge.md)
  only. MIDI tracks label the first slot **Plugin**. M/S appear once.
- Every section stays reachable by scrolling; a hidden drawer gives its width back.

## UI10.4 target (approved 2026-11-11, board "Fix 1")
Name as the title, then a TRACK block (arm, monitor, record mode, offset, chain latency / PDC wait,
lanes), then the signal chain in the [mixer strip](mixer.md)'s order: Input, Trim, Inserts, Sends,
Automation mode, Pan / Width, Fader and meter with its readout, Mute / Solo, Output. Width is the
[width knob](../components/width-knob.md) fan. One shared section model builds both strips.
