---
name: Checkbox
kind: component
kit: composer::style::LookAndFeel::drawToggleButton
status: kit
tokens: [field, accent, text, divider]
used-in: [fx-rack, settings]
snapshot: pending
---

# Checkbox

## Purpose
A boolean setting with a visible label ("Skip first note", settings switches).

## Anatomy
`juce::ToggleButton`: a small `field` box with a `divider` edge, an `accent` check when on, the label
to its right in `text`.

## Behaviour
Changing it invokes a registry command (one per row when it belongs to a row, as in the Articulation
Split), so it can be bound to a key; the tooltip shows the live binding.

## Do / Don't
- Don't use a checkbox for a mode with more than two values; use a segmented control.
