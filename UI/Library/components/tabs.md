---
name: Tabs
kind: component
kit: composer::style::TextToggle (since UI10.3; drawTabButton kept for JUCE tab bars)
status: kit
tokens: [panel, field, text, secondary, accent]
used-in: [window]
snapshot: snapshots/shared-controls.png
---

# Tabs

## Purpose
Switches the lower panel between Editor, Mixer and FX Racks. The three tabs sit centred in the
status row at the bottom of the window.

## Metrics
About 110 × 20 each, 11-px text.

## Current (UI10.3, 2026-11-11)
The tabs become flat text like BROWSER: EDITOR · MIXER · FX RACKS in 10-px uppercase, `secondary`
off, `accent` for the shown panel, `text` on hover, a 1 × 10-pixel `divider` between items, 20-pixel
hit targets with 8-pixel padding, keyboard focus an `accent` edge.

## Legacy tab painter (drawTabButton)
Front tab `peacock` with `text`; others `panel` with `secondary`, `field` on hover; keyboard focus an
`accent` edge. Each tab is a registry command.
