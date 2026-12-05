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
