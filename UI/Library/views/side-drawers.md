---
name: Side drawers
kind: view
status: app-local
source: [Source/Browser.cpp, Source/PlaylistPanel.cpp, Source/MonitorFxPanel.cpp, Source/PluginList.cpp, Source/PresetList.cpp, Source/AudioFileList.cpp]
components: [list-row, segmented-control, text-field, power-button, chip]
snapshot: snapshots/side-drawers.png
---

# Side drawers

Full-height drawers from below the transport to the status row. Left: the
[channel strip](channel-strip.md). Right, one at a time: Playlist, Monitor FX, Browser.

- **Browser** (D94): 248 wide (200–400 by its left edge), × closes, BROWSER chip in the status row.
  Bold title; a `field` well with Tracks | Racks | Plugins | Audio segments (`peacock` active), each with its
  own search. Racks: TEMPLATES and MY RACKS groups, bold categories with ▾/▸ and counts, indented
  presets with FX/Instrument captions. Plugins: FAVOURITES, INSTRUMENTS, EFFECTS by maker, format
  caption, ☆/★ (`solo`). Drags outline their target in `accent` or show a 2-pixel `accent` bar where
  they land. Library path as a 10-px `secondary` footer.
- **Browser › Audio** (D05, `snapshots/browser-audio.png`): a FOLDERS heading, then each folder the composer
  added (per-user settings) as a bold ▾/▸ row with its file count, subfolders indented 12 px, files as
  22-pixel rows captioned "m:ss · FORMAT" (rate and channels in the tooltip). The search filters file names and
  opens the folders holding a match. Cmd-click builds a multi-selection; rows drag onto the arrangement and
  Return imports onto the selected track at the playhead. A top-level folder's menu: Show in Finder, Rescan
  Folder, Remove Folder from Browser (`danger`). Empty state: two lines of `secondary` text and "Add folder…".
  The footer shows the selected file's path.
- **Playlist**: `inspectorWidth`, 26-pixel entries (index, colour bar, name, length); the playing
  entry an `accent` outline.
- **Monitor FX** (D60): slot rows painted with the power glyph; excluded from renders.
