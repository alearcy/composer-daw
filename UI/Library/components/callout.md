---
name: Callout
kind: component
kit: none yet (JUCE CallOutBox)
status: app-local
source: [Source/RackEditor.cpp (MappingEditor, ModulationEditor), Source/PluginPicker.h, Source/AutomationControls.h (AutomationPicker, AutomationPointEditor), Source/AudioImportViews.h]
tokens: [panel, field, text, secondary, peacock]
used-in: [fx-rack, track-lanes, mixer, channel-strip, arrangement]
snapshot: snapshots/callout-plugin-picker.png
---

# Callout

## Purpose
A small anchored editor for one object, instead of a separate window: macro mapping, modulation
amount, plugin picker (Replace…), automation parameter picker, point value editor.

## Anatomy
A solid `panel` box with a 1-pixel `divider` edge pointing at its anchor (kit `drawCallOutBoxBackground`: no translucency, no shadow); bold title, then the content (search field, list rows,
fields); action buttons bottom right (Cancel, primary).

## Behaviour
Escape or a click outside closes and discards unless the content commits live; Return commits.
One commit is one undo step.

## Do / Don't
- Don't open a separate window for a single-object edit.

## Plugin picker (UI10.7, `Source/PluginPicker.h` over `Source/PluginList.h`)
The one way to choose a plugin. It opens directly beside the slot that asked (no menu step, no second
pop-up): focused search, Maker | Category segment, a "New rack" row first, FAVOURITES, RECENT, then
every plugin grouped by maker (the Browser's Plugins list). One row per plugin, its installed formats
in the caption with the preferred one first (Settings › Plugins › Preferred format, AU by default on
macOS); the row's context menu loads another format. No menu ever lists plugins.

Entry points: an empty instrument slot (strip and mixer), "Add audio effect…" and the mixer's "+", insert-before/after and Load audio effect… in a slot's menu, New FX send…, a Monitor FX add, a rack's Add node › Plugin… and Replace…. Recent plugins and the preferred format are per-user settings (`ProjectSession::recentPlugins`, `preferredPluginFormat`).

## Audio import (D05, `Source/AudioImportViews.h`)
`ImportProgressView` is a call-out drawn the same way (panel, divider edge, an arrow at its anchor) that lives
in the arrangement instead of a CallOutBox, so it updates at the timer rate while the session keeps playing:
"Importing N files", one row per file with its state, a recessed groove with the `accent` fill under the file
being written, Cancel import. `RefusedFilesView` is the content of a CallOutBox: warning glyph, "N files were
not imported", FILE and REASON rows, the primary OK (Return or Escape closes).
