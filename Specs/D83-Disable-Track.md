# D83 — Disable and enable a track

Status: DONE 2026-11-20. Automated checks pass; acceptance 2 (GUI) and 3 (real project) confirmed by the composer ("ok tutto testato, chiudi e fai commit"); reported by the composer, not observed here. Spec approved 2026-11-20 ("Approvo la spec"). Mockup (Claude Design, approved 2026-11-20, "Approvo tutto"): https://claude.ai/artifact/FBjkMPtdGhC5oNmqmEYnon — board 1 the header button states and disabled rows, board 2 mixer strips, context menu, callout, Commands search.
Builds on [D81](D81-Freeze-Track.md) (plugin unload/reload through Tracktion's `process` flag,
`settleProcessing`, `reconcileFreezes`), [D21](D21-Track-Mute-And-Solo.md) (track state buttons),
[D26](D26-FX-And-Bus-Tracks.md) (buses, FX tracks, sends), [D27](D27-Track-Folders.md) (folders),
[D80](D80-Render-Mixdown-Stems.md) (render and stems) and [D17](D17-Commands-And-Keybindings.md) (commands).

## Interview (2026-11-20)

- **Unload**: the instrument and every insert of the track are unloaded from memory; Enable reloads them.
- **Editing**: parts of a disabled track stay editable, silently; they are drawn attenuated.
- **Control**: a button on the track header and the mixer strip, the track context menu and commands.
- **Which tracks**: instrument, audio, hybrid, FX/bus tracks and folders (a disabled folder disables its children).
  Frozen tracks are not offered (their plugins are already unloaded; mute silences them).
- **Render**: disabled tracks are left out of the mixdown and are not offered as stems.
- **Persistence**: saved with the project; a reopened project does not load a disabled track's plugins.

## Behaviour

1. **What Disable does.** The track leaves the playback and render graphs (Tracktion's track `process` flag, which
   also covers a folder's children): its parts, instrument, inserts, sends, fader and meter produce nothing. Every
   external plugin hosted on the track (instrument and inserts, also inside racks) is unloaded: its state is
   flushed into the document, its window closes, the instance is released. Record arm and input monitoring are
   switched off and unavailable while disabled.
2. **Enable.** Reloads those plugins with their saved state and puts the track back in the graphs. A plugin that
   fails to load follows the existing missing-plugin path (D88); the track is enabled all the same. Only plugins
   that the disable unloaded are reloaded; a plugin the user switched off for other reasons stays off.
3. **Editing while disabled.** Parts can be created, edited, moved, resized, split, glued and deleted; the piano
   roll opens normally and stays silent (no note audition). The instrument and insert slots cannot be opened
   (their plugins are not loaded): the gesture shows the callout "Track is disabled. Enable to open plugins."
   Inserts can still be reordered or removed; adding or replacing a plugin is refused with the same callout.
   Name, colour, order, folder, mute, solo, fader, pan, sends and routing stay editable.
4. **Routing consequences.** A disabled bus or FX track passes nothing: tracks routed or sending to it are silent
   there, without changing their own state. A disabled track that is a sidechain source feeds silence. The master
   track cannot be disabled.
5. **Folders.** Disabling a folder disables it and every track inside, unloading their plugins; enabling it enables
   them. A child's own disabled state is kept: enabling the folder does not enable a child that was disabled on its
   own, and a child of a disabled folder shows as disabled but its own button is unavailable.
6. **Several tracks.** The button and the commands act on every selected track that can take them, as one undo
   step. Undo and Redo disable and enable (plugins follow through the same reconcile path as D81).
7. **Freeze.** Freeze is not offered on a disabled track and Disable is not offered on a frozen one.
8. **Render and export.** Disabled tracks are excluded from the D80 mixdown and are not listed as stems; bounce
   in place (D82) and glue across tracks treat them as silent.
9. **Visual.** The header and mixer strip of a disabled track are dimmed and their meter is blank; parts are drawn
   attenuated (as frozen parts). The disable button shows the state; its tooltip names the live binding.
10. **Persistence.** The state is the track's `process` attribute plus the plugins' `process` flags, stored in the
    `.composer` file. Older builds open the track as Tracktion would (not processed, plugins not loaded). On open,
    a disabled track's plugins are not instantiated.
11. **Commands (D17).** `Disable Track`, `Enable Track`, `Toggle Track Enabled` (the button), in Actions,
    Commands search and assignable; no default keystroke. The context menu shows the toggle with its live hint.

## Out of scope

Disabling the master track, automatic disable of idle tracks, disabling individual inserts beyond the existing
bypass, a per-folder "disable all except".

## UI

To be prepared in Claude Design and approved before implementation: the disable button on the track header and
the mixer strip (enabled, disabled, disabled by folder, unavailable) beside M, S and freeze; the dimmed header,
strip and lane; the context-menu item; the callout. Components come from `UI/Library` (`track-state-button`,
`callout`).

## Acceptance

1. Automated: disabling an instrument, audio, hybrid, bus and folder track removes it from playback and render
   output (rendered silence, other tracks unchanged), unloads every hosted external plugin and closes windows;
   enabling restores the same audio within −90 dBFS and the plugins' state; undo/redo round-trips; save/reopen
   keeps the state without instantiating plugins; folder/child precedence; frozen tracks refused; D80 excludes
   disabled tracks from mixdown and stems; command discovery, availability and remapping.
2. GUI (composer): the button, context menu and commands disable and enable selected tracks; parts stay editable
   while silent; the plugin-open callout appears.
3. Real project (composer): disabling heavy instrument tracks lowers memory use (Activity Monitor) and enabling
   reloads them with their sound.

## Implementation (2026-11-20)

- State: `composerDisabled` on a track or a folder definition (`Source/TrackDisable.h`); a folder covers its
  members, nested folders and its bus. A bus folder's bus row acts on its folder. Tracktion's own track `process`
  flag is not used: its listener rewrites every plugin's flag inside Undo, which JUCE refuses.
- Graph: the build-local EditNodeBuilder (`cmake/TracktionMidiSafety.cmake`) skips a disabled track in
  `createNodeForTrack`, so playback and every render leave it out and what is routed into it is silent there.
- Plugins (`Source/ProjectSessionDisable.cpp`): `reconcileDisabled` unloads every hosted plugin of a disabled track
  through the plugin `process` flag (state flushed, window closed) and marks it `composerDisableUnloaded`; enabling
  loads only marked plugins, so a freeze's unloaded plugins stay unloaded. Only the flags (and the arm and audio
  monitor switched off) are in the undo step; the plugins follow the flags after every change (the command, Undo,
  Redo, open, unfreeze, and a poll that catches a track moved into or out of a disabled folder).
- Refusals: open plugin editors, load an instrument or insert, add a rack or rack preset, arm, monitor, freeze,
  bounce, and glue of audio parts (glue renders the track, which a disabled track does not play; MIDI-only glue joins
  parts and stays available).
- UI: `style::DisableButton` (kit), `HeaderSlot::power` between monitor and freeze; header, visual folder row and
  mixer strip buttons; track menu Disable/Enable Track(s); folder menu Disable/Enable Folder; dimmed names, chips and
  strips; attenuated parts; channel strip slots "· off" with the call-out on click.
- Commands: Disable Track, Enable Track, Toggle Track Enabled (registry 523 → 526), no default key.

### Differences from the boards, resolved
- Glue of audio parts on a disabled track is refused (item 3 listed glue as editable): rendering a disabled track
  would produce silence.
- The Commands search rows show the category only; the board's "no disabled track selected" note is the row's
  unavailable state.
- The mixer strip dims its controls to 45 % rather than recolouring each one.

## Evidence (2026-11-20)

- `TransportTests --disable` (ctest DisablePlayback): disable silences the track with the other track unchanged
  (residual < −90 dBFS), unloads every hosted plugin, one undo step, arm off and refused, parts editable, plugin
  open/add/freeze refused; enable restores the mix (< −90 dBFS) and the plugins; undo/redo round-trip with the
  plugins and the arm following; folder disable, own flag kept inside a disabled folder, a track moved into a
  disabled folder is disabled and plays again when moved out; a disabled bus silences its source; the master is
  refused; the render mix leaves a disabled track out (< −90 dBFS) and it is not a stem; save/reopen keeps it
  disabled with no plugin created. No JUCE assertion.
- `ProjectSessionTests --disable-ui` (ctest DisableUI): the three commands, Commands search, header/folder/mixer
  buttons in the four states, header and folder buttons' clicks, track and folder menu rows, "· off" slots, open
  refused. Real-component renders: `UI/Library/snapshots/disable-headers.png`, `disable-mixer.png`,
  `disable-strip.png`, compared with the approved boards.
- `ComposerStyleTests`: the disable column and the master's MONO span (the MONO check had not followed D81's freeze
  column; corrected).
- Not observed here (closed on the composer's confirmation): GUI gestures (acceptance 2) and the real-project memory check (acceptance 3).
- Observed, not D83, since fixed: a render left unnamed undo steps above the last real one (Tracktion's undo timer
  split the render's plugin-state writes; `renderSupport::RenderWrites` now holds one transaction for them).
