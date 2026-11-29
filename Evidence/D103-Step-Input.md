# D103 — Step input from a MIDI keyboard · evidence

[Specification](../Specs/D103-Step-Input.md)

## Implementation

- `Source/StepQueue.h`: `step::Queue`, a fixed 256-slot `juce::AbstractFifo` per device (SPSC); the
  MIDI thread only pushes; overflow is a flag read and cleared by the message thread.
- `ProjectSession::startStepListening / stopStepListening / takeStepEvents` (`Source/ProjectSession.cpp`):
  one `StepListener` per matching physical input of the active part's track (all inputs when it follows
  all); vanished devices are dropped without being touched; `removeListener` runs under Tracktion's
  listener lock before a listener is destroyed; the session destructor stops listening.
- `Source/StepInput.h`: the step logic (chord steps, rest, back, tie, lengths and feels, fixed velocity),
  writing through `addNotes` / `editNotes` / `deleteNotes` named *Step input* (D37 growth included).
- `MainComponent`: the STEP chip and its controls, the UI-timer drain and the auto-off (play, record,
  editor closed, active part changed); thirteen commands registered first so their keys win while on.
- `PianoRoll::setStepCursor`: the 12 % `accent` band one step wide at the playhead.

## Evidence (2026-11-13)

- `cmake --build build-tracktion-matched -j8`: app and tests build. `ctest` in `build-tracktion-matched`:
  15/15 passed; `ctest` in `build-style-kit`: 1/1 passed.
- `MidiFunctions` (`Tests/MidiFunctionsTests.cpp`, `queueChecks`): order, the full queue refusing the
  newest events, the overflow reported once and cleared.
- `MidiFunctionsSession` (`Tests/MidiFunctionChecks.h`, `steps`, `stepUI`): a chord written on the last
  release with keyboard velocities and the repeat ignored; one *Step input* undo step; stray note-offs;
  rest; dotted eighth with fixed velocity; tie; back three times over tie, rest and chord; the whole-note
  triplet; part growth; off state; settings round trip; listening refused without a track input; the
  registry entry; the tool row (STEP after Length, controls shown only while on); the shared keys 3, `.`,
  → and ⌫ acting as step keys while on and unavailable while off; closing the editor turning it off.
- `CommandChecks` count 433 (with the D102 Strum addition). Real-component render: `UI/Library/snapshots/step-input.png`.

GUI check in the running Debug app (2026-11-13): with the track input on Any, STEP turned on (chip lit;
1/8 ▾, the triplet and dotted glyphs and Velocity: Keyboard ▾ in place of Length and Legato; the status
row "Step input · 1/8 · keyboard velocity · → rest · ⇧→ tie · ⌫ back"; the step band at the cursor);
→ twice advanced two eighths; 3 set a quarter (band one beat wide); `.` lit the dotted glyph ("1/4
dotted"); ⌫ moved the cursor back to the last rest's start (1.3.480); Space started playback and turned
step input off (Length and Legato back).

Not claimed: notes from a physical MIDI keyboard through the real listener (none was played; the step
logic is checked with injected events), listening, Release and Windows.
