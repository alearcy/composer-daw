# D100 — MIDI tracks and audio tracks · evidence

[Specification](../Specs/D100-MIDI-And-Audio-Tracks.md)

## Implementation (2026-11-13)

- **Model.** `trackKind` (`Source/TrackRouting.h`): `composerTrackKind` = `midi` | `audio` on hybrid-role tracks,
  with `isMidi` / `isAudio` and the four refusal sentences. `insertChannel` writes it inside the creating
  transaction; `addTrack` (MIDI), `addAudioTrack`, `NewTracks::kind`. The role-based `acceptsInstrument` /
  `acceptsMidiRoute` are gone: instrument, instrument rack, external MIDI destination, MIDI input, MIDI
  monitoring, MIDI parts (add, paint, move, paste), MIDI recording, capture and chord targets require a MIDI
  track; audio input and audio monitoring require an audio track. `canAcceptMidiParts` (was `canAcceptParts`)
  and `canHoldParts`.
- **Migration.** `assignTrackKinds()` runs at open (after `ensureBusReturns`), for a new composition, and after
  loading a track preset: the approved rule, with no undo and no dirty flag. A MIDI track keeps
  `composerAudioInput` / `composerAudioMonitor` in its state; `audioInputMatches` and `updateAudioInputs` never
  connect them, so older builds read the file unchanged.
- **Signal path.** The fixture confirmed the problem first: with an instrument, an audio part on the track was
  silent (1 impulse of 2). Tracktion's dry level was rejected: the dry copy inside `ExternalPlugin` is not
  delayed by the plugin's latency, so it would play early. Instead the D21 builder patch
  (`cmake/TracktionMidiSafety.cmake`, `createPluginNodeForList`) splits the input at the Plugin slot of a MIDI
  track that holds audio parts (`Source/TrackKindNodes.h`): the slot gets the MIDI alone
  (`ComposerSlotMidiOnlyNode`), a non-owning tap carries the audio alone (`ComposerAudioPartTapNode`), and a
  `SummingNode` joins them before the first insert, delaying the tap by the slot's latency (native PDC). Tracks
  without audio parts keep their graph unchanged. The D38 telemetry does not count that alignment delay as a
  PDC wait. No allocation, lock or I/O on the audio thread (MIDI storage reserved in `prepareToPlay`, as the
  other Composer nodes).
- **Commands.** `addTrack` is now "New MIDI Track"; `addAudioTrack` ("New Audio Track", appended ID, no default
  key) is in the Tracks menu, Commands search and Actions. Kind-specific commands are unavailable on the other
  kind (`midiTrack` / `audioTrack` predicates in `MainCommands.cpp`); `trackInput` opens the one input of the
  kind.
- **UI.** Kit glyphs `trackMidi` and `trackAudio` lead the name (14 px, 12 px compact, `secondary`). Header,
  channel strip and mixer strip: one input of the kind; one monitor button (MIDI monitoring, or audio
  monitoring through the registry command with its feedback warning); the Plugin slot, notes glyph, take chip
  and record mode on MIDI tracks only; an audio track's third route field is `FX: <inserts>`. The header's
  Plugin field reads `Plugin: <instrument>` as drawn. The track context menu lists each kind's own rows.
  `Source/TrackCreationMenu.h` is the one creation menu (the band's "+" and the new empty-space menu).
  Sequencer and mixer empty space: double-click MIDI, Cmd+click audio, right-click menu. Add Multiple Tracks:
  a four-segment type row (MIDI, Audio, FX, Bus); the Instrument row stays and dims for the other three.
  FX Racks: no instrument drop target on an audio track (the drop reports "Audio tracks take audio effects
  only"); insert racks already took no MIDI nodes or instruments.

## Validation (2026-11-13)

- **Automated:** `rtk proxy cmake --build build-tracktion-matched -j8`; `rtk proxy ctest -j4` in
  `build-tracktion-matched`: 17/17 passed; `build-style-kit` 1/1 (both new glyphs paint inside their target).
  - `TrackKinds` (`TransportTests --track-kinds`): a MIDI track with an instrument, a MIDI part and an audio part
    renders both impulses, exact sample gap and 2:1 level ratio, at 44.1/48 kHz, blocks 64/512, instrument
    latency 0 and 300 samples, before and through a 137-sample insert; with an instrument rack the audio part
    plays once at the same time and level as without it.
  - `TrackKindsSession` (`ProjectSessionTests --track-kinds`): creation of both kinds (names, one undo, Add
    Multiple Tracks with folder, FX/bus have no kind); every refusal with its reason; save/reopen; migration of a
    document saved without kinds (only the audio-input-without-instrument-or-MIDI track becomes audio; the MIDI
    track keeps its saved route; clean, no history; round trip); registry names, search, no stolen key,
    availability per kind, the audio track's menu rows, the empty-space menu rows and live bindings,
    right-click / double-click / Cmd+click in the sequencer and in the mixer (strips create nothing), undo.
  - Updated: `AudioInputChecks`, `AudioInputDeviceChecks` (audio input on audio tracks), `CommandChecks` (433
    actions, audio monitor on an audio track, Plugin slot titles), `TrackRoutingChecks` (menu rows per kind),
    `ChromeAndToolsChecks` (Tracks menu), `MixerChecks`, `MasterTrackChecks`.
- **GUI:** real-component render `UI/Library/snapshots/track-kinds-headers.png` (`ProjectSessionTests
  --track-kinds <folder>`): a MIDI and an audio header at Big (76) and Mini (30) heights, matching boards 1 with
  the differences above. The Debug app was launched with `open -n` and its process verified. Menus, dialog,
  drags and the gestures were not driven by hand.
- **Listening / hardware and hand-driven GUI (user, 2026-11-13):** "fatte verifiche e funziona tutto". An audio
  part on a MIDI track can only be heard after D05 import; until then that case rests on the fixture.
