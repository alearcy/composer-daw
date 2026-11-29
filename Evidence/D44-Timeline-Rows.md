# D44 — Timeline rows: bars, time, timecode, samples · evidence

[Specification](../Specs/D44-Timeline-Rows.md)

## Evidence

- Code: `Source/Timecode.h` (pure arithmetic, drop-frame, label steps), `Source/TimelineRows.h`
  (shared row painter), session API in `ProjectSession`, rulers in `Arrangement.cpp` / `PianoRoll.cpp`
  (ruler height now grows per row, also in `TempoLane`), transport and menus in `MainComponent.cpp`,
  commands in `MainCommands.cpp`.
- Automatic, 2026-10-29: `rtk cmake --build build-tracktion-matched --parallel 6` succeeded;
  `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` → **5/5 passed**, with
  `Tests/TimecodeChecks.h` (arithmetic incl. 29.97/59.94 DF, session, save/reopen, undo, commands,
  ruler menu ticks); rerun 5/5 after the frame-rate review.
- Offscreen render (not committed) of the arrangement with all four rows at 29.97 DF from
  `00:59:58;00`: rows stack, captions sit in the header column, timecode marks land on round labels.
- GUI launch and gestures, 2026-10-29: verified by the composer ("verified and works").
- Listening, hardware: **not verified**.
