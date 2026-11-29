# D90 — Locators: loop, punch in/out, project start/end · evidence

[Specification](../Specs/D90-Locators.md)

## Evidence (2026-10-30)

- Build: `ComposerDAWApp ProjectSessionTests TransportTests MidiEditingTests TracktionProbe` and
  `ComposerStyleTests` built.
- Automatic: `ctest --test-dir build-tracktion-matched` **5/5 passed**; `ctest --test-dir build-style-kit`
  **1/1 passed** (punch glyph stays inside its target). `Tests/LocatorChecks.h`: arithmetic, model
  (defaults, validation, undo/redo, dirty flag, automatic vs manual loop, follow-content end, tempo
  change, save/reopen, marker loop, stop at end/loop wins/start after end), arrangement band gestures
  (draw, move, resize, refused reverse, Alt, Escape, click, punch row, project grips, cursor), piano-roll
  band in project beats with cancel, commands and menus. Existing tests updated for the 30-pixel band
  and the registry count (151).
- Native software MIDI: `TransportTests --punch` **PASS** — only notes inside 2..4 kept beside an
  existing one, a held note ends on punch out, preview filtered, one undo removes the take, a new
  part on an empty track spans exactly the punch zone, punch without range refuses. `--recording`
  (D15) still PASS.
- Not verified: GUI launch and gestures in the running app, physical MIDI timing, listening.
- Limits: a Tracktion loop-record that stores passes as clip takes is filtered on the visible
  sequence only; render (D80) will read `projectRange()` but does not exist yet.

## Follow-up 1 (composer, 2026-10-30)

"La parte l'ha creata dove ho fatto punch in/out, ma le note me le vedo spostate (MIDI editor)."

- Cause: trimming the part a punched take created used Tracktion's synced `setStart`, which hides the
  trim in the clip offset; the editor and the previews read part-local beats without the offset, so
  every note drew shifted by the trim. `applyPunch` now moves the bounds and shifts the notes by the
  same amount (the D37 pattern); the offset is untouched.
- Automatic: `TransportTests --punch` now also requires the note to sit at its absolute beat inside
  the trimmed part (fails on the old code: local start = absolute start); PASS. ctest 5/5 passed.
  GUI: not re-verified.

## Follow-up 2 (composer, 2026-10-30)

"Non mi apre il progetto con i locator che ho salvato" (`Examples/locators.composer`; status: "La nota
deve avere durata positiva e rimanere nella parte.")

- Cause: a punched note cut at punch out ends exactly on the part end, but the part length is read
  back from seconds and can fall 1e-15 beat short, so the shared note check refused the file on open.
- `ProjectSession::validate` accepts a nanobeat (1e-9) of rounding past the part end.
- Automatic: `LocatorChecks` opens `Examples/locators.composer` and checks punch, project end and the
  13 notes; it fails with the composer's message without the tolerance and passes with it. ctest 5/5
  passed. GUI: not re-verified.
- GUI (composer, 2026-10-30): punch recording places the notes correctly and the example reopens.
