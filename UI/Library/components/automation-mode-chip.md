---
name: Automation mode chip
kind: component
kit: composer::style::paintAutomationModeChip; app AutomationModeChip (Source/AutomationControls.h)
status: mixed
tokens: [field, secondary, accent, danger, disabled, controlEdge]
used-in: [track-header, mixer, channel-strip]
snapshot: pending
---

# Automation mode chip

## Purpose
A channel's automation mode, Read / Touch / Latch / Write.

## Anatomy
A `field` chip with the mode's full word and ▾ in 10-px text, never a letter. Read `secondary`,
Touch and Latch `accent`, Write `danger`; text colour only, no fill. While writing, a 6-pixel
`danger` dot leads the word. With global read off it dims to `disabled`.

## Metrics
58 × 20 in a track header (from a 240-pixel column); full strip width in the mixer, under sends and
above pan; a labelled "Automation" row in the channel strip.

## Behaviour
Click opens the mode menu: Read, Touch, Latch, Write (danger), current ticked, then "All channels
to Read"; each a registry command with its live binding.

Unlit, it draws the 1-pixel `controlEdge` edge inside its bounds (`paintControlEdge`, `divider` while disabled); lit, the fill stands alone. See the control edge in [foundations](../foundations.md).
