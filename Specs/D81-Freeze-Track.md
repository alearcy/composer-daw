# D81 — Freeze and unfreeze a track

Status: DONE 2026-11-20. Automated checks pass; GUI gestures and the real-project check confirmed by the composer (acceptance 2 and 3, "ora funziona", "Sì, chiudi D81"); reported by the composer, not observed here. Spec approved 2026-11-20 ("Approvo la spec"). Mockup (Claude Design, approved 2026-11-20, "Approvo tutto"): https://claude.ai/artifact/CbXZB1zBiXYCMbFjWc4yMP — board 1 the arrangement with the freeze button's four states and frozen parts (composer's comment, 2026-11-20: "il freeze deve essere un tasto simile a quello di S e M" and "andava bene il fiocco di neve, ma doveva essere dentro un pulsante come S e M" — the snowflake glyph inside a raised button beside M and S, lit `accent` with a dark glyph, replacing the first draft's bare glyph), board 2 the freeze point in the insert list (default, dragging, frozen) and the mixer strip, board 3 the progress card, the stale question, the missing-file notice and Commands search.
Builds on [D80](D80-Render-Mixdown-Stems.md) (the offline render path, `settleTrackOutputs`, tail),
[D08](D08-Hybrid-Instruments.md) (hybrid tracks, instruments), [D26](D26-FX-And-Bus-Tracks.md) (inserts, sends),
[D71](D71-Part-Edge-Time-Stretch.md) (prepared stretch audio), [D77](D77-Gain-Trim-Automation.md) (gain stages),
[D78](D78-Global-Transposition.md) (global transposition) and [D17](D17-Commands-And-Keybindings.md) (commands).

## Interview (2026-11-20)

- **Freeze point**: chosen per track, a movable point in the insert chain (as Tracktion's Freeze Point).
- **Plugins**: the frozen instrument and inserts are unloaded from memory, not just bypassed; unfreeze reloads them.
- **Editing**: the parts of a frozen track are locked; changing notes needs Unfreeze.
- **Hybrid tracks**: the whole track is frozen, MIDI and audio parts together in one file.
- **Extent**: the whole track, 0 to the end of its last part, plus an automatic tail.
- **Persistence**: the freeze is saved with the project; a reopened project does not load the frozen plugins.
- **Control**: a button on the track header and on the mixer strip, acting on every selected track, plus commands.
- **Stale freeze** (tempo, global transposition, chords driving the track): the change asks at that moment.

## Behaviour

1. **What is frozen.** The track's signal at its freeze point: every part (MIDI through the instrument, audio parts
   with their gain stages and stretch), the instrument, and every insert before the freeze point, rendered offline
   to one 32-bit float stereo file at the project sample rate. Inserts after the point, fader, pan, sends, output
   route, mute, solo and their automation stay live. The track sounds as before within −90 dBFS.
2. **Freeze point.** A separator row in the track's insert list, dragged between inserts. Default: after the last
   insert (everything frozen). It can sit before the first insert (instrument only). It is stored per track and
   cannot be moved while the track is frozen.
3. **Extent and tail.** From 0 to the end of the track's last part, plus a tail (default 2 s, 0–30 s, set in
   Settings › Render; one value for every freeze). A track with no parts cannot be frozen.
4. **Unload.** After the file is written the instrument and the frozen inserts are unloaded: their state stays in
   the project, their windows close, their memory is released. The frozen file plays in their place.
5. **Locked while frozen.** The track's parts cannot be edited, moved, resized, split, glued, deleted, recorded
   over or opened in an editor for change (the piano roll opens read-only); frozen inserts and the instrument slot
   cannot be opened, replaced, reordered or removed; automation of their parameters is kept but not editable.
   Parts are drawn attenuated. Any such gesture shows a callout: "Track is frozen. Unfreeze to edit." Track
   name, colour, order, folder, mute, solo, fader, pan, sends, live inserts and routing stay editable. Record arm
   and input monitoring are off and unavailable. Deleting or duplicating a frozen track is allowed (a duplicate is
   frozen too, sharing no file).
6. **Unfreeze.** Reloads the instrument and inserts with their saved state, removes the lock and deletes the frozen
   file. A plugin that fails to load follows the existing missing-plugin path; the track is unfrozen all the same.
7. **Several tracks.** The button and commands act on every selected track that can take them; tracks are frozen
   one after another with one progress card (D80's status card: per-track rows, total bar, Cancel). Cancel keeps
   the tracks already frozen and leaves the current one live. Each freeze or unfreeze is one undo step per gesture;
   undoing a freeze unfreezes, undoing an unfreeze freezes again from the same settings (it renders again).
8. **Which tracks.** Tracks that hold parts: instrument, audio and hybrid tracks. Not bus, FX, folder, master,
   chord, marker, tempo or transposition tracks. A track whose instrument feeds other channels (multi-output) is
   refused with a callout naming the reason. A track used as a sidechain source keeps feeding its listeners from
   the frozen signal when the sidechain taps at or after the freeze point.
9. **Persistence.** Files live in `<project folder>/Frozen/`, named by track id. The frozen state, freeze point and
   file reference are stored in the `.composer` file (optional attributes; older apps open the track live). On
   open, frozen plugins are not instantiated. A missing or unreadable file shows a notice naming the tracks and
   unfreezes them. An unsaved project freezes into its temporary folder and the files move on first save. Save As
   copies the files.
10. **Stale freeze.** A change outside the track that alters what it would play (tempo or time-signature edits,
    global transposition, chord changes on a chord-following track) asks once per gesture, listing the affected
    frozen tracks: **Refreeze now** / **Later** / **Unfreeze**. Later leaves the old file playing and marks the
    tracks stale (a warning tint on the freeze button, tooltip "Freeze is out of date"); `Refreeze Stale Tracks`
    renders them again. Undoing the change clears the mark when the content matches again.
11. **Render and export.** D80 renders, D79 glue of other tracks and playback use the frozen file as the track's
    signal; nothing is reloaded.
12. **Commands (D17).** `Freeze Track`, `Unfreeze Track`, `Toggle Freeze` (the button), `Refreeze Stale Tracks`,
    all in Actions, Commands search and assignable; no default keystroke. Availability follows item 8 and the
    selection. A freeze in progress suspends commands as a render does; `Cancel Render` cancels it.

## Out of scope

Bounce in place (D82), disabling a track without freezing (D83), freezing buses, FX tracks and folders, freezing a
time range, editing the frozen audio, a per-track tail.

## UI

To be prepared in Claude Design and approved before implementation: the freeze button on the track header and the
mixer strip (live, frozen, stale, unavailable), the frozen track's lane (attenuated parts), the freeze-point
separator in the insert list, the locked inserts, the progress card for several tracks, the stale question and the
missing-file notice. Components come from `UI/Library` (`track-state-button`, `notice-box`, `callout`, the render
status card).

## Acceptance

1. Automated: a frozen track's output equals its live output within −90 dBFS for each freeze-point position
   (before the first insert, between two, after the last); fader, pan, sends and live inserts act on the frozen
   signal; a hybrid track freezes MIDI and audio parts together; the file is range plus tail long; frozen plugins
   are not loaded (after freeze and after reopen) and return with their state on unfreeze; edits to locked parts
   and inserts are refused; freeze, unfreeze and their undo; several tracks with cancel; save, reopen, Save As and
   a missing file; each stale cause raises the question and each answer does what it says; D80 mix with a frozen
   track equals the mix with it live; commands, availability and Commands search.
2. GUI: the button on header and strip, the separator drag, locked gestures and callouts, the progress card and the
   stale question work in the app (TEST_GUI.md section).
3. The composer freezes instrument tracks of a real orchestral project, hears no difference, sees memory and CPU
   drop, and reopens the project frozen.
4. Real-component snapshot matches the approved mockup.

## Resolved points

1. Multi-output instruments are refused (item 8): a track whose Plugin rack is used by another channel, or that
   sends from before its freeze point, cannot be frozen and says why. Freezing every channel together is possible
   later.
2. The freeze is app-owned, not Tracktion's `Track::setFrozen`: Tracktion refuses a track that outputs to another
   track (every channel here feeds the master track), keeps the plugins loaded, stores its file in the temporary
   folder and plays the plugins again in a render. Probed 2026-11-20 before any UI.

## Differences from the spec above, resolved in implementation

- **Item 5, editors**: a frozen part is not selected and no editor opens on it (the piano roll does not open
  read-only). Every edit path goes through the selection or a pointer gesture on the part; making the part inert
  locks them all at once. To confirm by the composer.
- **Item 7, undo**: undoing an unfreeze freezes again without rendering. A freeze never overwrites a file (each
  takes a new name), so the file an undo or redo step names is still on disk.
- **Item 9, files**: the package's own `Frozen/` folder (`Name.composer/Frozen/<track id>-<n>.wav`), beside `Audio/`;
  Save As copies it and an untitled document keeps it in its temporary media folder until the first save. Files no
  frozen track names are removed when a document opens (the history is empty then).
- **Item 10, the question**: asked once per change when the gesture ends (the window polls while no mouse button is
  down), not inside the command. A change to the track's own parts that slips past the lock raises it too.
- **Item 12, commands**: six, with `Move Freeze Point Earlier` and `Move Freeze Point Later` (the freeze point drag
  is a user action and needs its commands).
- **First 40 samples**: where playback starts or jumps, Tracktion's wave node fades the first 40 samples of a file
  in, as for every audio part. A frozen track equals the live one within −90 dBFS from there on.

## Implementation (2026-11-20)

- **Graph** (`Source/FreezeNode.h`, patched into the build-local `EditNodeBuilder` by
  `cmake/TracktionMidiSafety.cmake`): in a frozen track's plugin chain a `WaveNode` of the frozen file replaces the
  clips and the plugins up to the last frozen one, in playback and in renders alike; the plugins after it process
  it. The same path serves D80 renders, so nothing is loaded for them.
- **Engine** (`Source/ProjectSessionFreeze.cpp`): `freezeTracks` (prepares audio as a render does, renders each
  track through `createRenderJob` with every plugin from the freeze point on switched off, then writes the freeze
  in one transaction), `unfreezeTracks`, `setFreezePoint`, `freezeRefusal`, the stamp (`freezeStale`,
  `takeNewlyStaleFreezes`, `freezeStaleCause`) and `reconcileFreezes` (after undo, redo and open). Track properties:
  `composerFrozen`, `composerFrozenFile`, `composerFrozenLast` (the last frozen plugin, so a plugin added later is
  live), `composerFrozenStamp`, `composerFreezePoint` (the first live insert). The tail is the application setting
  `freezeTailSeconds`.
- **Unloading**: Tracktion's `process` plugin flag, written through the history after the plugin's state is
  flushed. Two Tracktion behaviours are handled there: its reaction to the flag can read a stale cached value (the
  property change is sent again once the write is done), and "instance prepared" survives the instance (the empty
  slot is initialised, or a reloaded instance would never be prepared). Racks used by one channel unload their
  hosted plugins; ARA plugins of parts stay loaded.
- **Locks**: frozen parts leave the selection (`selectPart`, `selectParts`, `restoreSelection`); part, note,
  clip-target, record-arm, insert, trim and instrument mutators refuse with "Track is frozen. Unfreeze to edit.";
  the arrangement's hit test skips frozen parts.
- **Package**: `projectPackage::save` copies `Frozen/`.
- **UI**: `style::FreezeButton`, `Icon::freeze`, `HeaderSlot::freeze` in the kit; the header and mixer buttons, the
  attenuated parts and the call-out (`Arrangement.cpp`, `Mixer.cpp`); the freeze point row and frozen slots
  (`ChannelStrip.cpp`); `MainComponent::freezeTracks/unfreezeTracks/toggleFreeze/pollFreezes`; `RenderStatusView`
  takes plain row names; Settings › Render › Freeze tail. Library: `UI/Library/views/freeze.md`,
  `components/freeze-button.md` and the views it touches.

## Evidence (2026-11-20, Debug macOS arm64, Tracktion 3.5 / JUCE 9.0.5)

- `cmake --build build-tracktion-matched --parallel 8`: app and tests build.
- `ctest --test-dir build-tracktion-matched -j2`: 54/54 passed. New: `FreezePlayback` (`TransportTests --freeze`: a
  hybrid track with a sine instrument, an audio part, two inserts and the fader frozen at each of the three
  freeze-point positions: residual against the live render under −90 dB after the wave de-click, the plugins before
  the point unloaded and back on unfreeze, the frozen slots and parts locked with no history left by a refusal, a
  live insert still bypassable, undo and redo freezing and thawing with no render, the file as long as the parts
  plus the tail, the fader acting on the frozen signal, a refreeze and a cancelled refreeze, the tempo marking the
  freeze out of date once and undo clearing it, a D80 mix with the frozen track equal to the live one with no
  plugin loaded, save and reopen frozen with no plugin loaded and the unnamed files removed, Save As copying the
  file, a missing file opening live and reported once, a bus refused, two tracks in one undo step, a cancel keeping
  the first) and `FreezeUI` (`ProjectSessionTests --freeze-ui`: the six commands, availability, Commands search,
  the freeze point commands, two tracks frozen from the command behind the card, the header buttons' states, the
  locked part, the out-of-date question with Later and Refreeze Stale Tracks, Unfreeze Track, the missing-file
  notice). `CommandChecks.h` counts 521 actions.
- Real-component snapshots, compared with boards 1–3: `UI/Library/snapshots/freeze-headers.png`,
  `freeze-point-live.png`, `freeze-point-frozen.png`, `freeze-stale-question.png`, `freeze-missing-notice.png`.
- Composer, 2026-11-20 (first run in the app): the freeze point row snapped back after a drag. The move was stored,
  but the channel strip rebuilds only when its model signature changes and the freeze point was not in it; it is
  now (`ChannelStrip::modelSignature`). `FreezeUI` checks that the row moves after the command and after a drag
  (synthetic mouse events on the row). 54/54 again.
- Not observed here (closed on the composer's confirmation): GUI gestures in the app (the button click, the freeze point drag with a real pointer, the call-out, the card's Cancel);
  hosted third-party instruments and sample libraries (memory released, reload time, state after unfreeze: the
  tests use in-process test plugins); racks and ARA parts on a frozen track; listening; the transposition and chord
  causes of the out-of-date question (the tempo cause is tested); the mixer strip snapshot.
