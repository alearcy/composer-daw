# D112 — Range selection: history and evidence

- 2026-12-04: composer interview; spec written.
- 2026-12-04: spec approved ("Approvo, fai il mockup"). Mockup made with Claude Design:
  https://claude.ai/artifact/55M3QaNcCScFYE5vXdboAP. Not rendered or checked visually by the author.
- While preparing the mockup: Control on a part's edge band already stretches (D71), so the Ctrl+drag range
  excludes the edge bands. R is Record and Cmd+Shift+X is Export MIDI, so other default keys are proposed.
- Spec and mockup approved: "Approvo, implementa". Implemented.
- Automatic checks (macOS, `build-tracktion-matched`): `cmake --build build-tracktion-matched -j 8`; `ctest`:
  `RangeSelectionSession` (`ProjectSessionTests --range`), `RangeSelectionUI` (`--range-ui [renders dir]`), full
  suite 68/68 passed.
- The window test found the drag gate refusing audio rows (it asked for a MIDI-accepting track); fixed.
- Existing checks changed to the approved behaviour: `StretchUI` (Control-click opens no menu), 565 registered
  commands, the Edit menu list, eight arrangement tools.
- Real-component snapshots compared with the mockup by the author: `UI/Library/snapshots/range-selection.png`,
  `range-cursor.png`. Differences kept: "Tab to" label and combo box instead of one "Tab to: …" button; the overlay
  uses the kit values (16 % / 55 %), not the mockup's 12 % / 80 %; the refusal message wording differs slightly.
- Choices not stated in the spec: Duplicate's inserted time holds the tempo, meter and automation in force at the
  range end; after Delete and close gap a cursor remains; the first Tab to transients on a never-analysed file
  analyses it on the message thread.
- Not done: app launched and driven by hand, listening to the cut edges, CI on a pull request.
- 2026-12-05, first trial by the composer: Undo did nothing after Copy-type edits; the Range tool showed no pointer;
  Duplicate and close gap should act on the range tracks only (replaces the approved "whole project" ripple).
  - Undo: Tracktion sorts a track's clips on a later message-loop turn through the UndoManager, which became a step
    of its own above the edit. `runUndoStep` now sorts inside the step; `RangeSelectionSession` pumps the loop.
  - Pointer: `toolCursor` had no entry for the Range icon.
  - Found on a copy of the composer's project: close gap failed with "Part no longer exists." because D76 comp
    segments were treated as parts. `partsAcross` now skips them.
  - The whole-project time maps (tempo, meter, chords, markers, blocks, locators) were removed.
  - Checked with a temporary probe on a copy of that project (24 tracks, takes): close gap and Duplicate, then one
    Undo, on every track with parts: 42 runs, all restored (two differ by 6e-14 beats). The undo test fails
    without the sort in `runUndoStep`.
  - Sorting every track broke `Assistant` ("one undo, one user step"); `runUndoStep` sorts only the tracks whose parts
    changed. Final run: full `ctest` 68/68, the project-copy probe 42/42; `ClefApp` rebuilt in
    `build-tracktion-matched` and `build-release`. Not yet tried by hand in the app.
- 2026-12-05: the composer keeps both Tab modes and makes Transient the default. The setting key changed (the
  feature is unmerged), so a value stored during the first trial does not override the new default.
- 2026-12-05, second trial: "Undo still does not work", after a restart on the composer's project. Reproduced on a
  copy of it with the composer's plugin list: its 11 dormant Melodyne parts fail to open on every ARA
  reconciliation. `setUpAra` kept the dead proxy, dropping it stopped playback, and with the project's plugins
  loaded that stop wrote their state into the history, so Undo took that step instead of the edit (the split
  stayed). A D87 defect, present before D112. Fixed in `setUpAra`: a proxy that did not open is discarded at once.
  On the copy, one Undo, Redo and Undo then worked over three rounds. Regression test in `RangeSelectionChecks`
  (fails without the fix: playback stops). `ctest` 68/68.
- Same trial: the range staying highlighted after Delete is the specified behaviour; not changed.
- 2026-12-05: the composer confirms Undo works and asks to close D112. The failing Melodyne is attributed by the
  composer to the quarantine left by the plugin-quarantine trials (the app settings do list a quarantined
  Melodyne VST3); no separate diagnosis.
