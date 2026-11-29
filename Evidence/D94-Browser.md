# D94 — Browser · evidence

[Specification](../Specs/D94-Browser.md)

## Implementation (2026-11-05)

Security follow-up 2026-11-12: rack/track preset reads share the bounded, DTD-free XML policy described
in [D03 — Security follow-up](D03-Arrangement.md#security-follow-up--2026-11-12).

- Model (`ProjectSession.cpp`, end): `trackPreset` copies each channel's flushed Tracktion tree without clips,
  mute, solo, monitoring, pin or hidden state; internal outputs and sends keep the channel ID, external ones
  become name + role (`composerPresetOutputName/Role`, `composerPresetSendName/Role`); D58 sidechain feeds
  and `sidechainSourceID` are dropped; the racks the channels play and the folder definitions go in `RACKS`
  and `FOLDERS`. `loadTrackPreset` remaps channels and racks together with Tracktion's `remapIDs` plus
  `remapRackReferences` (split out of D59.5's `remappedRackTree`), renumbers folders and aux returns, inserts
  before the target channel, reconnects by name and role, applies bus-folder routing, one transaction.
  `addEffectRack` (rack cabled In → effect → Out at an insert position) and `addInstrumentTrack` (track at the
  drop point, then the existing async loader). Per-user `browserView` (width, segment) and `favouritePlugins`.
- Library: `RackLibrary.h` became `PresetLibrary.h` (`presetLibrary`), extension per library; a preset's
  `kind`/`count` are read from the file head.
- UI: `RackBrowser` became `PresetList` (Racks or Tracks), `PluginList`, `Browser` (header, segments, grip),
  `PresetSaver` (save dialog, new category, Overwrite / Keep both, shared by racks and tracks). Drop targets:
  arrangement timeline (between rows, header), mixer (strip, Plugin slot, between inserts, between strips),
  FX Racks row and graphs (D59.5 targets plus plugins, Empty nodes). `MainComponent` owns the dock state.
- Differences from board 14: BROWSER sits at the right end of the bottom status row (the board drew it in
  the tool row; moved at the user's request, board updated); the Plugins footer shows the plugin count only (no scan date is recorded); the inspector
  has no ⋯ menu, so the save lives in the Tracks menu and the context menus. An instrument dropped as a new
  track loads in a second undo step through the async loader, as D93; a track preset's plugins load as on
  project open, inside the preset's one undo step.

## Evidence (2026-11-05)

- Automatic: `Tests/BrowserChecks.h` (round trip through a `.composertrack` file: name, colour, fader, pan,
  mute not kept, rack with plugin state, send reconnected by name; undo/redo one step; bus folder with two
  tracks recreated with its own bus and routing, original untouched; another document: missing send named
  and dropped, output on the master, reconnect once present; effect rack cabling and undo; instrument track
  placement; dock exclusivity with Playlist and Monitor FX; save dialog and new category; insert below the
  selection; arrangement drops between rows and on a header; mixer strip drop; favourites and search).
  `RackPresetChecks` updated for the Racks segment; command count 252; D93 Tracks menu check includes the
  save. Full CTest 5/5.
- Snapshot of the real component (`BrowserTracks.png`, `BrowserPlugins.png`, `BrowserWindow.png` from the
  checks with `COMPOSER_NODE_SNAPSHOTS`) compared with board 14: layout, segments, captions and alignment match.
- GUI: app launched and stayed up; the window was not captured (screen capture showed only the desktop), so
  panel, drags, Finder reveal and Trash are not yet verified by hand.
- Listening: not done.
