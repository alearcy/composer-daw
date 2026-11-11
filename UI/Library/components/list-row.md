---
name: List row
kind: component
kit: none yet
status: app-local
source: [Source/Browser.cpp, Source/PluginList.cpp, Source/PresetList.cpp, Source/PlaylistPanel.cpp, Source/PluginPicker.h, Source/StartupChooser.h, Source/Commands.h (CommandPalette), Source/SettingsPanel.h]
tokens: [panel, field, accent, peacock, text, secondary, disabled]
used-in: [side-drawers, startup, command-palette, settings, callout]
snapshot: pending
---

# List row

## Purpose
One entry in a vertical list: browser items, presets, plugins, playlist entries, recent sessions,
command results, settings categories.

## Anatomy
Name in `text`, optional `secondary` caption (maker · format, kind, path, length) right-aligned or on
a second line; optional leading colour bar or glyph. Category rows are bold with ▾/▸ and a count;
group headings are 11-px uppercase `secondary`.

## Metrics
22 (browser, picker), 26 (playlist, settings sidebar, parts column), 44 (session chooser, two lines).

## States
hover lifts to `field`; selected: `field` (or `panel`) fill plus the [selection edge](selection-edge.md);
"current" (playing playlist entry) an `accent` outline; picker selection may be `peacock`;
unavailable (missing file) `disabled` with "(Not found)"; favourite ★ in `solo`.

## Behaviour
Arrow keys move the selection, Return opens, type-to-search where a search field exists. Drag
sources show a 2-pixel `accent` bar where they would land.

## Do / Don't
- Open issue (UI10.7): seven list implementations with different heights and selection cues;
  consolidate the row painter into the kit.

## Plan
The row painter is consolidated with UI10.7, where the plugin picker and the Browser share one plugin list.
