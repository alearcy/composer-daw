---
name: Segment display
kind: component
kit: composer::style::paintSegmentDisplay, segmentsFor
status: kit
tokens: [text, danger]
used-in: [transport-bar]
snapshot: snapshots/transport-bar.png
---

# Segment display

## Purpose
The transport's position counters, read as one hardware counter (D57).

## Anatomy
Soft-white seven-segment digits over faint unlit "8" ghosts in a dark recessed well, right-aligned;
narrow separators for `.` `:` `;`.

## Format display (UI11)
`composer::style::FormatDisplay`: the audio device's rate and bit depth in the same well, 112 px
("48 kHz 24 bit", units 10 px `secondary`) or 72 px (two numbers around a 1 × 12 `divider`). `disabled` "--"
without a device, `controlEdge` edge on hover, never `danger`. A click runs Audio settings.

## States
`text` normally, `danger` only while the transport records. While typed into, the primary slot
shows a plain [text field](text-field.md).

## Behaviour
The position counters follow the display's frame rate (UI11), not the status poll.
At the minimum window width the secondary (time) counter yields to the glyphs and returns when it
fits; the bars counter always stays.
