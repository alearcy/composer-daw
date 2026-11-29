# D82 — Bounce in place: overwrite the part or a new track · evidence

[Specification](../Specs/D82-Bounce-In-Place.md)

## Implementation (2026-11-20)

- **Shared render** (`Source/ProjectSessionGlue.cpp`): `renderGlue`'s body became `renderParts(PartsRender)`: the
  given parts of one track by themselves, through the plugins a predicate keeps on, written pitch (D78), latency
  compensated. The glue calls it as before; `outerCrossfades` is a private static of the session.
- **Engine** (`Source/ProjectSessionBounce.cpp`): `bouncePlan` (targets, skipped, refusal), `bounceInPlace`
  (prepares audio as a render does, renders every part into `Audio/<part> Bounce.wav`, then one transaction
  "Bounce in Place"), `lastBounceSettings` (`composerBounce` on the edit root, outside the history). What a signal
  point prints: Instrument the Plugin slot; Post-insert every plugin before the fader that is not a send or a meter;
  Post-fader the same and the fader. New track loads the channel's own track preset (`trackPreset` /
  `loadTrackPreset`, now with `ownStep = false` to join the caller's undo step) without the printed plugins and the
  racks only they used, as an audio track directly below the source, in its folder, routed to the same destination.
  `sumOverlaps` (`ProjectSessionFades.cpp`) marks a track's overlaps as summed; `adoptCrossfades` uses it.
- **One undo step**: Tracktion's own timer starts a transaction while renders run one after another, which left the
  first render's plugin-state writes behind as an unnamed step; the bounce holds an `Edit::UndoTransactionInhibitor`.
- **Tracktion patch** (`cmake/TracktionMidiSafety.cmake`, build-local `ComposerExternalPlugin.cpp`): a `layout`
  property taken away again (the undo of a plugin's first state flush, which the track preset makes) is no longer
  applied to the instance as an empty layout.
- **UI**: `Source/BounceDialog.*` (board 1), `MainComponent::bounceSource/openBounceDialog/bounceAgain/runBounce`
  behind `RenderStatusView`, `Arrangement::showRefusal` (the frozen call-out, now for any message), the part, track
  and Edit menus. Commands `bounceInPlace` (⌃B) and `bounceAgain` appended to the registry. Library:
  `UI/Library/views/bounce.md` and the views it touches; `TEST_GUI.md` section.

## Evidence (2026-11-20, Debug macOS arm64, Tracktion 3.5 / JUCE 9.0.5)

- `cmake --build build-tracktion-matched --parallel 8`: app and tests build.
- `ctest --test-dir build-tracktion-matched -j2`: 56/56 passed. New: `BouncePlayback` (`TransportTests --bounce`: a
  MIDI track with an instrument that rings a quarter second, an audio part between two MIDI parts, two inserts, the
  fader at −6 dB and a send. The plan for a whole track, for given parts and without muted parts; a new track at each
  signal point with the residual against the live project under −90 dB after the wave de-click (the send compared
  for Instrument and Post-insert, removed for Post-fader), the track directly below, an audio track, the source parts
  muted, one file per part, each part as long as its source plus its audible tail with overlapping tails summed,
  the inserts copied for Instrument only, the fader copied or neutral, one undo step, undo and redo; one part
  bounced alone with a file of part plus tail, stereo; Replace with the instrument only whatever signal is asked,
  the tail stopped at the next part, the inserts still acting, undo bringing the MIDI back; a cancel leaving no
  file and no history; a frozen track and a MIDI track with no instrument refused, the rest bounced; a routing
  channel no target; +3 global transposition heard once after the bounce; the bounce and the last choices through
  save and reopen) and `BounceUI` (`ProjectSessionTests --bounce-ui`: the two commands, ⌃B, availability, Commands
  search, the dialog's defaults, the unavailable signals of Replace part and their tooltip, the sends note and the
  window's height, a bounce to its new track behind the card, Bounce in Place Again with no dialog, the dialog from
  the track menu with its skipped targets, Escape, Replace part by Return on the last choices, a frozen track opening
  no dialog). Existing checks updated for the two commands (`CommandChecks.h` counts 523 actions), the Edit menu
  (`ChromeAndToolsChecks.h`) and both part menus (`ProjectSessionTests.cpp`, `AudioEditingUIChecks.h`).
- Real-component snapshots, compared with boards 1 and 2: `UI/Library/snapshots/bounce-dialog-new-track.png`,
  `bounce-dialog-replace.png`, `bounce-dialog-post-fader.png`, `bounce-new-track.png`. The dialog matches board 1
  except the Tail slider (the kit's value slider). In `bounce-new-track.png` the parts show no waveform (the
  thumbnails were not ready in the test window); the Replace result has no snapshot.
- Not observed here (closed on the composer's confirmation): GUI gestures in the app (the window, the card and its Cancel, the menus, the call-out, which the
  tests do not show); listening; hosted third-party instruments, reverb tails and plugins with latency; racks as
  inserts copied to a new track; an audio part with gain curve, stretch or reverse (rendered by the path the glue
  tests cover, not bounced in a test); fader and pan automation under Post-fader and copied automation; Replace on a
  part that crossfades with a neighbour; the frozen-track and multi-output refusals' wording in the app.
- Seen while testing, not changed: a freeze of several tracks runs its renders one after another without the undo
  inhibitor the bounce needed, so it can leave the same unnamed undo step behind.
