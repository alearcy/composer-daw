# D46 — Several MIDI parts in one editor, with per-part visibility · evidence

[Specification](../Specs/D46-Multi-Part-Editor.md)

## Evidence (2026-10-30)

- Build: all `build-tracktion-matched` targets built.
- Automatic: `ctest --test-dir build-tracktion-matched` **5/5 passed**; `ctest --test-dir build-style-kit`
  **1/1 passed**. `Tests/MultiPartChecks.h` (**D46 multi-part editor PASS**): selection order and
  active part, editor frame and span, new notes into the active part, cross-part edit with per-part
  growth and one undo, left growth of a non-active part, cross-part delete, ghost/hidden rules and
  active hand-off, visibility outside history, group move with refusals, save/reopen of selection,
  active part and visibility, active-part deletion hand-off; arrangement Cmd-click, Shift range,
  group drag and undo, click-collapse, marquee, Select all parts of track, group delete; editor
  column show/hide, the six editor commands, note click activating its part. Existing checks updated
  for the registry count and the Edit > Parts submenu.
- GUI: the Debug app launched (process up, macOS microphone prompt); window and gestures not
  inspected. Composer GUI acceptance, listening and hardware: not tested.
- GUI (composer, 2026-10-30): "perfetto funziona" — accepted.
