---
name: Side drawers
kind: view
status: app-local
source: [Source/Browser.cpp, Source/PlaylistPanel.cpp, Source/MonitorFxPanel.cpp, Source/PluginList.cpp, Source/PresetList.cpp]
components: [list-row, segmented-control, text-field, power-button, chip]
snapshot: snapshots/side-drawers.png
---

# Side drawers

Full-height drawers from below the transport to the status row. Left: the
[channel strip](channel-strip.md). Right, one at a time: Playlist, Monitor FX, Browser.

- **Browser** (D94): 248 wide (200–400 by its left edge), × closes, BROWSER chip in the status row.
  Bold title; a `field` well with Tracks | Racks | Plugins segments (`peacock` active), each with its
  own search. Racks: TEMPLATES and MY RACKS groups, bold categories with ▾/▸ and counts, indented
  presets with FX/Instrument captions. Plugins: FAVOURITES, INSTRUMENTS, EFFECTS by maker, format
  caption, ☆/★ (`solo`). Drags outline their target in `accent` or show a 2-pixel `accent` bar where
  they land. Library path as a 10-px `secondary` footer.
- **Playlist**: `inspectorWidth`, 26-pixel entries (index, colour bar, name, length); the playing
  entry an `accent` outline.
- **Monitor FX** (D60): slot rows painted with the power glyph; excluded from renders.
