---
name: Callout
kind: component
kit: none yet (JUCE CallOutBox)
status: app-local
source: [Source/RackEditor.cpp (MappingEditor, ModulationEditor), Source/PluginPicker.h, Source/AutomationControls.h (AutomationPicker, AutomationPointEditor)]
tokens: [panel, field, text, secondary, peacock]
used-in: [fx-rack, track-lanes, mixer, channel-strip]
snapshot: pending
---

# Callout

## Purpose
A small anchored editor for one object, instead of a separate window: macro mapping, modulation
amount, plugin picker (Replace…), automation parameter picker, point value editor.

## Anatomy
A `panel` box pointing at its anchor; bold title, then the content (search field, list rows,
fields); action buttons bottom right (Cancel, primary).

## Behaviour
Escape or a click outside closes and discards unless the content commits live; Return commits.
One commit is one undo step.

## Do / Don't
- Don't open a separate window for a single-object edit.
