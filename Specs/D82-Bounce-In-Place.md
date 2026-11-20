# D82 — Bounce in place: overwrite the part or a new track

Status: DONE 2026-11-20. Automated checks pass; acceptance 2 (GUI in the app) and 3 (a real project, by ear) closed on the composer's request ("chiudi pure D82"); reported by the composer, not observed here. Spec approved 2026-11-20 ("Approvo la spec"). Mockup (Claude Design, approved 2026-11-20, "Approvo tutto"): https://claude.ai/artifact/7tp6RpJgAFyX2FZGekfMdr — board 1 the Bounce dialog (New track · Post-insert, Replace part with the two unavailable signals and their tooltip, Post-fader with skipped targets and "Sends are not copied."), board 2 the arrangement before and after each destination and the refusal call-outs, board 3 the progress card, the part/track and Edit menus and Commands search.
Builds on [D80](D80-Render-Mixdown-Stems.md) (the offline render path, `settleTrackOutputs`, the status card),
[D81](D81-Freeze-Track.md) (rendering a track's signal at a point of its chain, frozen tracks),
[D79](D79-Glue-Tool.md) (a rendered file replacing parts in one undo step, written pitch, latency alignment),
[D08](D08-Hybrid-Instruments.md) (hybrid tracks), [D26](D26-FX-And-Bus-Tracks.md) (inserts, sends),
[D77](D77-Gain-Trim-Automation.md) (gain stages) and [D17](D17-Commands-And-Keybindings.md) (commands).

## Interview (2026-11-20)

- **What it acts on**: the selected parts; with no part selected, the selected tracks whole (0 to the end of the
  last part). Not a locator range.
- **Signal point**: chosen at each bounce: instrument only, post-insert, or post-fader and pan.
- **Overwrite**: replaces the part with audio on the same track; the MIDI is gone except through Undo. On the same
  track only the instrument is printed (pre-insert), so the inserts, fader and pan keep acting on the audio and on
  the track's other parts. Post-insert and post-fader are offered only with New track.
- **New track**: the source stays as it is with the bounced parts muted. The new audio track inherits everything that
  is not printed.
- **Several parts**: one audio part per source part, never consolidated.
- **Tail**: asked at each bounce.
- **Flow**: a dialog on the last choices, plus a command that repeats them without the dialog.

## Behaviour

1. **Targets.** With parts selected: those parts, on any number of tracks. With none: every part of each selected
   track. MIDI and audio parts alike (an audio part is bounced with its gain stages, stretch, fades and reverse, as
   D79). Muted parts are skipped. Tracks that hold no parts, and bus, FX, folder, master, chord, marker, tempo and
   transposition tracks, are not targets.
2. **Signal point.**
   - *Instrument*: the part through the track's instrument (or the audio part as it plays), before the first insert.
   - *Post-insert*: through every insert of the track.
   - *Post-fader*: through inserts, fader and pan, with their automation.
   Sends, the output route and everything downstream (bus, master) are never printed. Mute and solo do not change a
   bounce. The file holds the written pitch (D79): the track plays as written while it renders, and the audio part
   follows global transposition as any audio part does.
3. **Destination: Replace part.** Instrument point only. Each source part is replaced, on its own track, by an audio
   part with the same start, name and colour. The MIDI part is removed (Undo restores it). The instrument stays
   loaded: other MIDI parts of the track still play it.
4. **Destination: New track.** One new audio track per source track, inserted directly below it, named
   "<track name> Bounce", same colour and folder. It holds one audio part per source part. The source parts are
   muted (not the track); nothing else on the source changes. The new track inherits what is not printed:
   - *Instrument*: copies of the inserts (with state and automation), fader, pan, sends, output route.
   - *Post-insert*: fader, pan, sends, output route (with automation).
   - *Post-fader*: 0 dB, centre, no inserts, no sends, same output route.
   With the source parts muted, the new track sounds as the source did within −90 dBFS (sends included for the
   first two points; for post-fader the sends are not reproduced and the dialog says so: "Sends are not copied.").
5. **One part per part.** Each source part is rendered alone (the track's other parts silent), so overlapping tails
   never bleed into a neighbour's file. Each file is 32-bit float stereo at the project sample rate, stored in the
   package's `Audio/` folder as an ordinary pool file, named "<part name> Bounce.wav".
6. **Tail.** 0–30 s, a value slider in the dialog, default the last used (first time 2 s). The audio part is the
   source length plus the tail; where it overlaps the next part the ordinary overlap rule applies (both play on a
   new track; on Replace the tail is trimmed at the next part's start so no part is hidden, and the file keeps the
   full tail, recoverable by dragging the edge). A tail that is silent to the end (below −90 dBFS) is trimmed off the
   part automatically.
7. **Dialog.** `Bounce in Place…` opens a compact dialog: Destination (Replace part / New track), Signal (Instrument
   / Post-insert / Post-fader; the last two unavailable with Replace part, with a tooltip saying why), Tail, a line
   summarising the targets ("3 parts on 2 tracks"), Bounce and Cancel. Choices are raised buttons side by side.
   The last choices are remembered per project (outside the undo history, as D80's last settings).
8. **Bounce Again.** `Bounce in Place Again` runs with the last choices and no dialog; unavailable before the first
   bounce in the project.
9. **Progress and cancel.** Audio is prepared as for a render (D80 item 1), then parts render offline one after
   another behind D80's status card (one row per track, total bar, Cancel). The project changes only after every
   file exists: one undo step "Bounce in Place". Cancel or a failure deletes the files written and leaves the
   project untouched. Undo restores the parts (and removes the new tracks); the files stay in the pool.
10. **Refusals** (a callout, no history): a frozen track ("Track is frozen. Unfreeze to edit."); a MIDI part on a
    track with no instrument or a quarantined one (D88); a track whose instrument feeds other channels
    (multi-output, as D81) for post-insert and post-fader; an ARA part awaiting analysis. When some targets are
    refused and others are not, the dialog's summary line names the skipped ones and the rest are bounced.
11. **Commands (D17).** `Bounce in Place…`, `Bounce in Place Again`, in Actions, Commands search, the part and track
    context menus and the Edit menu, assignable; default ⌃B for the dialog (to confirm against existing bindings).
    Availability follows item 1 and the selection. A bounce suspends commands as a render does; `Cancel Render`
    cancels it.
12. **Persistence.** The result is ordinary parts, tracks and audio files; the last choices are an optional element
    in the `.composer` file. No schema bump.

## Out of scope

Bouncing a locator range, consolidating several parts into one file, printing sends or bus processing, bouncing
buses, FX tracks and folders, disabling the source track and unloading its instrument (D83), keeping the MIDI under
the audio as a take, mono files.

## UI

To be prepared in Claude Design and approved before implementation: the Bounce dialog (destination, signal with
its unavailable state, tail slider, summary line with skipped targets), the result in the arrangement for both
destinations (replaced part; new track below with the source parts muted), the status card rows, the menus and
Commands search. Components come from `UI/Library` (raised choice buttons, value slider, `callout`, the render
status card).

## Acceptance

1. Automated: for each signal point, a New-track bounce with the source parts muted equals the live track within
   −90 dBFS (after the 40-sample wave de-click), sends included for Instrument and Post-insert; a Replace bounce of
   a MIDI part equals the live track within −90 dBFS with the inserts and fader still acting; an audio part with
   gain curve, stretch and reverse bounces as it plays; several parts give one file each with no bleed from
   neighbours; tail length, the silent-tail trim and the Replace trim at the next part; whole-track targets with no
   part selected; muted parts skipped; inherited inserts, fader, pan, sends, route and their automation per point;
   written pitch under global transposition; latency-compensated alignment; one undo step and redo; cancel and
   failure leave no file and no history; each refusal; partial refusal bounces the rest; last choices through save
   and reopen; Bounce Again; commands, availability, menus and Commands search.
2. GUI: the dialog, both destinations, the status card and Cancel, the context menus work in the app (TEST_GUI.md
   section).
3. The composer bounces instrument parts of a real project both ways and hears no difference.
4. Real-component snapshot matches the approved mockup.

## Resolved points

1. Default keystroke: ⌃B. No command had a Control binding, so it collides with nothing.
2. Replace on a track with a single MIDI part leaves the instrument loaded and idle; unloading it is D83's job.

## Differences from the spec above, resolved in implementation

- **Item 1, targets**: the session has no "no part selected" state once a part has been selected, so the source is
  explicit: the command acts on the selected parts; with none, or when it is run from a track's context menu, on the
  selected tracks whole (the track menu carries both commands for this).
- **Item 6, the silent tail**: a tail is trimmed where it stays under −120 dBFS, not −90: a cut at −90 left the
  bounce at −87.9 dB against the source, short of the −90 dB of acceptance 1.
- **Item 6, overlapping tails on a new track**: an overlap of two audio parts normally becomes a D70 crossfade, which
  would fade the tail and the next part's start. The overlaps of a bounce track are remembered as summed (as the
  overlaps of a pre-D70 document are), so the tail and the next part play together as they did live; moving or
  trimming one of them later turns the overlap into an ordinary crossfade.
- **Item 6, Replace with a crossfade**: a part that crossfades with a neighbour keeps the crossfade as a fade on the
  new part (as the glue does) and takes no tail on that edge.
- **Item 10, ARA**: every ARA part is refused ("… is in ARA — Render ARA to Audio first."), as the glue refuses it,
  not only one awaiting analysis. A part whose file is missing is refused too.
- **Item 10, the summary line**: skipped targets are a separate `danger` line under the header, as on board 1.
- **Item 11, context**: category Arrangement. The commands are available with something to bounce in the selection;
  a target that cannot be bounced says why when the command runs.
- **Mono**: every file is stereo, a mono source included.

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
