# D83 — Disable and enable a track · evidence

[Specification](../Specs/D83-Disable-Track.md)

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
