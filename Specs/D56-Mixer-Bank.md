# D56 — Mixer bank, FX/bus/master docked right

Status: DONE 2026-10-31, accepted by the user (graphic refinements deferred to later tasks). Implements the mixer contract in [`UI/DESIGN.md`](../UI/DESIGN.md) ("Workspace and mixer"); reuses [D25](D25-Track-Inspector.md) strip semantics, [D26](D26-FX-And-Bus-Tracks.md) roles, [D27](D27-Track-Folders.md) folders, [D54](D54-Track-Visibility-Presets.md) visibility, [D11](D11-Track-Context-Menu.md), [D20](D20-Inline-Track-Renaming.md), [D55](D55-Header-Track-Meter.md) meters.

## Interview (2026-10-30)

- **Place**: a Piano Roll / Mixer tab switch in the lower panel; each view keeps its own working state. The switch is a registry command.
- **Strip** (92 px, touching, gap-separated): name, input, trim, plugin/inserts, sends, output, record arm/monitor, pan, width, M/S, fader with dB value and post-fader stereo meter.
- **Height**: sections are toggled for the whole bank from a mixer menu and one command per section; fader and meter always stay visible at the bottom, the upper part scrolls vertically when it does not fit.
- **Folders**: a folder bar (name + disclosure) above its children (rails, collapse and the bus folder's place were revised, see below.)
- **Selection**: shared with arrangement and inspector. With a multi-selection, moving a control on a selected strip moves all selected strips: fader by the same dB delta, pan relative, M/S/arm/width/trim applied to all; one undo step. A control on an unselected strip moves only that strip.
- **Dock**: FX returns, buses (bus folders included) and Master stay fixed right with their role accents (`ChannelRole`), in that order; only ordinary tracks scroll horizontally.
- **Visibility**: hidden channels (D54) have no strip; a collapsed folder shows only its bar. No mixer-specific visibility.
- **Persistence**: visible sections and the active lower tab are stored in the document (view state, not undoable).
- **Gestures**: right-click on the name opens the D11 track menu; double-click renames inline (D20), and Tab/Shift-Tab commit and edit the next/previous strip's name, wrapping round; drag reorders tracks (same order as the arrangement, one undo step); double-click or Option-click resets fader/pan/width/trim, as in the inspector.

## Revision (2026-10-31, user review)

- Pan and width are always shown, side by side, shrinking together on a narrow strip; their section toggles are retired.
- dB ticks beside each strip meter, labels on its left (0 dB kept first, colliding labels dropped). The mixer meter and its scale follow the fader's law over the fader's exact travel, so 0 on the cap meets 0 on the meter.
- Sends list only the assigned sends, then a "+" slot that opens the sends menu (create a send, or add an FX return).
- A bus folder's bus strip leads its members in the bank under the folder bar (alone when the folder is collapsed), not in the dock.
- Hold and sweep M or S across strips applies the same state, one undo step, like the arrangement.
- Folder open/closed in the mixer is its own state, independent of the arrangement; saved in the document (view state).
- The name sits at the bottom after the output, in a box tinted with the strip colour or the role accent. The strip colour (a track's colour, a bus folder's colour on its bus; `channelColour`) washes the whole strip background. No group rail on folder members or on the folder bar.
- Vertical fader caps are longer (22×40, travel inset 21) in the mixer and the D25 strip; FX, bus and master caps carry the role accent (FX red, bus blue-teal, master green), the arrangement badge colours; a bus folder's bus keeps the blue bus cap.
- Cables hang in a band under the strips: red from a send to its FX return, blue from a track output to a bus (not from a bus folder's members to its own bus). All are drawn; those touching the selection are lit, the rest dim.
- Send rows read pre/post glyph, slot, level knob, power (bypass); the glyph is `TapButton` (kit icons `sendPre`/`sendPost`: the tap branches above or below a fader cap; pre lights); the knob shows a dB bubble while it turns. The D25 strip uses the same glyph instead of its PRE/POST text button.
- The power glyph's inset scales with the button, so the mixer's 16 px insert power reads.
- The D25 strip's fader range is the engine's (-100..+6 dB, was +24) and its meter and scale follow the fader law over the fader travel, like the mixer (`ChannelStrip::faderFraction`).
- Editor (future audio editing too) and Mixer are side-by-side toggles centred in the status row, status messages right-aligned at its right end; the Piano Roll / Mixer tabs inside the panel are gone. Cmd-E toggles the piano roll, F3 toggles the mixer.

## Acceptance

- The bank never stretches to fill empty space; strips use the kit painters (`paintChannelBackground`, `paintLevelMeter`, `paintWidthKnob`, satin fader caps).
- Every strip control reads and writes the Tracktion channel; the inspector and arrangement headers update live and vice versa.
- Gang: relative dB fader moves clamp per channel at the fader range without losing the others' offsets within one gesture; one undo step per gesture.
- New commands (tab switch, each section toggle) appear in Commands search and keybindings, with live bindings in menus.
- Folder bar, dock order, hidden/collapsed filtering, reorder and gang survive save/reopen and undo/redo where they are model changes.

## Implementation

- `ProjectSession::mixerLayout()` (bank columns with folder chains, bus folders' buses leading their members, collapsed/empty folder placeholders, dock FX → bus → master), `channelValue`/`offsetChannels` (gang, clamped per channel from gesture-start origins), `mixerShown`/`mixerSections`/`mixerFolderCollapsed` saved as `composerMixerShown`/`composerMixerSections`/`composerMixerCollapsed`.
- `Source/Mixer.{h,cpp}`: horizontally scrolling bank under folder bars, fixed dock, one shared vertical scroll for the sections, meters on reader 2. Host menus reuse the inspector's handlers after the strip selects its channel.
- `MainComponent`: MIDI Editor and Mixer toggles in the status row, a Sections menu in the panel's tool row; the panel opens on the mixer without a part. Commands: Show piano roll, Toggle mixer (F3), six "Mixer: show …" toggles (the pan and width IDs are retired, never renumbered).
- `Mixer::cables()` lists the send and bus-output connections; `paintCables` draws them. `beginSweep`/`sweepTo`/`endSweep` paint M/S across strips. `roleColour` (ComposerTheme) is shared by the arrangement badge, the mixer and the D25 fader cap.
- Gang scope: fader, pan, width, trim (relative), mute, solo, monitor. Arm stays single (the app arms one track); send levels act on their own strip. Resets are absolute for the whole gang.
- Tracktion's fader tops out at +6 dB (0..1 position): the mixer fader and the gang clamp use `faderMaximumDb`. The D25 strip fader now uses the same range (revision).

## Evidence

- Revision, automated (2026-10-31): `MixerChecks` adds the bus folder's bus in the bank, independent mixer/arrangement collapse and its reopen, M/S sweep and its undo, two cables with role colours and selection lighting, the Mixer button toggle state. CommandChecks counts 207. ProjectSessionTests and TransportTests green; render `d56-mixer.png` inspected. App relaunched. Gestures by hand, listening: not verified.

- Automated (2026-10-30): `MixerChecks` — layout (folders, bus folder in the dock, hidden, collapsed placeholder, dock order), gang deltas/clamping/one undo, relative pan, view state save/reopen/clean, bank in the window (tab command, 92 px strips, dock at right edge, section commands, section scroll keeps the fader, real-fader gang and undo, mute on selection, folder-bar collapse, drag reorder and undo, piano-roll tab). CommandChecks counts 209. ProjectSessionTests and TransportTests green. Render `d56-mixer.png` inspected.
- GUI launch: the app starts and stays up (2026-10-30). Gestures by hand: not driven.
- Listening/hardware: not verified.
