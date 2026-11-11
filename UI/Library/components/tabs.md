---
name: Tabs
kind: component
kit: composer::style::LookAndFeel::drawTabButton
status: kit
tokens: [panel, field, text, secondary, accent]
used-in: [window]
snapshot: pending
---

# Tabs

## Purpose
Switches the lower panel between Editor, Mixer and FX Racks.

## Metrics
`tabHeight` 28.

## States
Current tab `text` on `field`; others `secondary`. Each tab is a registry command.
