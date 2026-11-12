# D94 — Browser

Status: CLOSED 2026-11-05 — user acceptance ("perfetto, chiudi"). Interview below. Extends [D59.5](D59-FX-Composer.md#d595--rack-browser) (rack
library, templates, save, manage, Empty and missing nodes, all unchanged) and moves its panel here.
Builds on [D93](D93-Track-Creation.md) (track creation, placement) and [D26](D26-FX-And-Bus-Tracks.md) (sends).
Mockup: board 14 of the [FX Composer canvas](https://claude.ai/artifact/LyNxXbKmBtQNC1qAitpPPk) ("14 · D94",
proposal 2026-11-05), to be accepted before code.

## Interview (2026-11-05)

Global right panel; the FX Racks rack browser is removed. A track preset is the full channel strip, no
MIDI parts. Dropping a track preset always creates a new track. v1 content: track presets, rack presets
and templates, installed plugins (no MIDI files). Segments with per-segment search. Plugins grouped
Instruments / Effects then maker, with Favourites. Plugins drop on empty space, an existing track, the
FX Racks row and graph, and mixer slots. Missing send targets reconnect by name, else are dropped with a
notice. Full body height, folds to a spine (revised the same day: shares the existing right dock, beside the arrangement only, no spine). A folder or bus preset carries its children. Track library
managed like the rack library. Plugin extras: double-click inserts, Rescan.

## Panel

- The browser is the third occupant of the right dock beside the arrangement, with the D53 Playlist and
  the D60 Monitor FX panel (revision 2026-11-05): one at a time, opening one closes the others, × in its
  header closes it. Review 2026-11-05 (app-wide rule, superseding "beside the arrangement only"): every side drawer takes the whole height, from below the transport bar to the status row; the arrangement and the lower panel (MIDI editor, Mixer, FX Racks and their toolbar) narrow between the channel strip and the dock. Checked in `Tests/BrowserChecks.h` with the editor open (window snapshot `Drawers.png`).
- Opened by View: Show browser and a BROWSER toggle at the right end of the bottom status row (revised 2026-11-05, was the tool row), lit while shown.
  248 px by default, its left edge dragged between 200 and 400; Playlist and Monitor FX keep 208. Width
  and active segment are per-user view state.
- Header: bold "Browser", a segmented control **Tracks | Racks | Plugins**, a `field` search that filters
  the active segment only. Rows, headings, hover, selection, drag feedback and the library footer follow
  the D59.5 browser contract (UI/DESIGN.md, rack browser paragraph).
- The FX Racks tab loses its browser column and spine. Every D59.5 drop target (rack row, empty rack
  graph, Empty node) accepts drags from this panel. Plugins cannot be dragged into Monitor FX, which never
  shows together with the browser.

## Tracks segment

- Library `~/Music/Composer DAW/Tracks`, created on first use; a category is a folder, a preset is one
  `.composertrack` file. Management as D59.5: new/rename/delete category, rename/delete/move preset
  (drag between categories), Reveal in Finder, delete to the macOS Trash, a non-empty category asks
  first. No factory templates.
- **Content**: name, colour, role, instrument with full state, every rack (D59.5 preset content), volume,
  pan, mute/solo off, sends with level and pre/post, input and output routing. No parts. A folder or bus
  saves itself with all its children and their internal routing.
- **Save**: "Save track as preset…" from the track context menu and the inspector: name and category
  (existing or new); a name clash asks Overwrite / Keep both ("Name 2") / Cancel.
- **Load**: drag onto track headers or empty arrangement/mixer space creates the track (or the folder
  and children) at the drop point; double-click creates it below the selection, else per D93 placement.
  Never replaces an existing track. One undo step; instrument loads use the existing async loader.
- **Unresolved references**: a send or output to an FX/bus track reconnects to a track of the same name
  and role; otherwise it is dropped (output falls back to Master) and one status-line notice lists what
  was missing. Missing plugins behave as D59.5 missing plugins. Hardware I/O not present on this machine
  follows the existing project-open behaviour.

## Racks segment

The D59.5 browser content as is: Templates, My racks, categories and presets, same load, save and manage
rules. "FX Racks: Show rack browser" opens the panel on this segment.

## Rack templates and presets dropped (revision 2026-11-05)

- On **empty space** (between arrangement rows, below the tracks, between mixer strips): a new Audio/MIDI
  track named after the template, holding the rack (an instrument template in its Plugin slot), selected,
  the rack in focus in the FX Racks tab; the track and its rack are one undo step.
- On an **existing track** (header or strip): the rack goes into its chain, last when the track already has
  inserts or racks; an instrument template takes the Plugin slot and asks "Replace the instrument X?" when
  it is occupied (a slot holds one instrument, so it cannot queue).
- The FX Racks row and graph behave as D59.5 (row: the end of the chain; empty rack: fills it).

## Plugins segment

- Groups **Favourites**, **Instruments**, **Effects**; Instruments and Effects split by maker. A row
  shows name and format (VST3/AU) in `secondary`; a star toggles Favourite (per-user). Search matches
  name and maker. A **Rescan** button in the segment runs the existing plugin scan.
- **Double-click**: an instrument creates a new Audio/MIDI track that loads it; an effect becomes a normal
  insert at the end of the selected track's chain (nothing selected: disabled). Revision 2026-11-05: a plugin
  dropped on a track is a normal insert, never a rack.
- **Drop targets**:
  - empty arrangement or mixer space, track headers' gaps: an instrument creates a new track loading it;
    an effect does nothing;
  - an existing track (header or mixer strip): an instrument goes in the Plugin slot ("Replace the
    instrument X?" when occupied), an effect becomes a normal insert at the end of the chain;
  - FX Racks row: a normal insert at the end of the chain; a rack graph: a new node at the drop point; an Empty
    node: the plugin takes its place (D59.5);
  - a mixer insert or instrument slot: inserts there, with the same occupied-slot question (an effect
    dropped between two inserts goes between them).
- Each drop is one undo step; the kind (instrument/effect) gates where the accent drop indicator shows.

## Commands

Registry, Actions list, Commands search, assignable keystroke (D17): View: Show browser (toggle),
Browser: Tracks, Browser: Racks, Browser: Plugins (open on that segment; again on the shown segment closes),
Tracks: Save track as preset… (also in the Tracks menu, the track and folder context menus). Rescan runs
the existing Discover plugins command (no second command for the same action). "FX Racks: Show rack browser" stays and maps to Browser: Racks; its existing
binding is kept. Library management stays in the panel's context menus and native text editing.

## Out of scope

MIDI files, audio files, plugin presets, factory track templates, hiding plugins, previewing presets
before load, replacing a track's strip from a preset.

## Acceptance (recorded separately)

- Automatic: track preset round trip (strip, instrument state, racks, sends, routing) through file and
  reload; folder preset recreates children and internal routing; send reconnect by name and drop with
  notice; overwrite / keep both; plugin drop on each target incl. occupied-slot question; rack presets
  still load from the new panel; old rack-browser command and binding still work; commands counted.
- GUI: dock exclusivity with Playlist and Monitor FX, resize, segments, search, every drag target, save dialog, Finder reveal, Trash delete,
  layout at minimum window width.
- Listening: a track preset loaded into another project sounds the same; recorded only when heard.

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
