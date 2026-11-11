# F06 — Transport test stability under parallel ctest

## Status

Fixed 2026-11-11. Automated only: the full suite under `ctest -j2 --repeat until-fail:25` passed
Transport 25/25 with no `tracktion_Edit.cpp:739` assertion. No GUI or listening change.

## Problem

`Transport` failed intermittently under `ctest -j2` (about 1 run in 17 before the fix, after
~11.5 s), passing alone and with `-j1`. Two separate defects shared the report:

1. **The real failure** was `require("Hosted transport advances")` in `checkTapDuringPlayback`
   (`Tests/TapTempoChecks.h`). The test rendered a fixed 40 blocks and pumped the message loop
   once; the transport publishes its position on the message thread, so under CPU load from the
   parallel test the published position had not left beat 4 yet. No shared file or device was
   involved: settings are already per-test temporary directories.
2. **The visible assertion** `tracktion_Edit.cpp:739` (`numUndoTransactionInhibitors == 0`) fired
   on every run, also alone, and was only logged. The D40 tap-tempo `UndoTransactionInhibitor`
   (`tapInhibitor`) outlived its edit: in `~ProjectSession` because it is declared before `edit` and
   so is destroyed after it, and on `newComposition`, `open` and `importMidi`, which replaced the edit
   without releasing it. A tap sequence in progress when the document changed kept the old edit's
   undo hold alive until its destructor.

## Fix

- `ProjectSession`: the destructor releases `tapInhibitor` before the edit dies; the three
  edit-replacement paths end the track-state gesture and reset the tap sequence and its inhibitor
  before the old edit goes. The conductor pass was already closed by `stop()`.
- `checkTapDuringPlayback`: both waits for the published position are bounded polls
  (`render(4)` up to 200 times) instead of fixed block counts.
- `CMakeLists.txt`: `Transport` and `PlaybackStartup` fail on any `JUCE Assertion failure` in their
  output, so an undo hold that outlives its edit is now a test failure, not log noise. `Transport`
  runs ~26–29 s, so its timeout is 60 s (was 30 s, 3 s of margin under `-j2`).

## Evidence

- Before: `ctest -j2` repeated (5 + 10 + 20 runs) failed Transport twice with
  "Hosted transport advances"; every Transport run logged `tracktion_Edit.cpp:739`.
- After: `ctest -j2 --repeat until-fail:25 --output-on-failure` — Transport 25/25 passed
  (25.95–28.98 s), PlaybackStartup passed, zero `tracktion_Edit.cpp:739` lines.
- Same run: `ProjectSession` failed once in 0.24 s with "A hidden window offers no anchor"
  (`Tests/MenuAnchorChecks.h`, F04). That check compares against a pointer position captured at
  its start, so a real mouse move during the run fails it. Unrelated to F06; fixed and recorded in F04.
