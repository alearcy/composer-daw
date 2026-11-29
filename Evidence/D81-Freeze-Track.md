# D81 — Freeze and unfreeze a track · evidence

[Specification](../Specs/D81-Freeze-Track.md)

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
