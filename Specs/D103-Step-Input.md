# D103 — Step input from a MIDI keyboard

Status: specified 2026-11-12 from the composer interview; spec and mockup approved by the composer
2026-11-12 (mockup revised after the composer's comments the same day); implemented 2026-11-13, automatic
acceptance met; live GUI check of the controls and keys done 2026-11-13 (below); a physical keyboard
trial and listening remain. Builds on [D32](D32-Note-Entry.md) (the Length value), [D39](D39-Adaptive-Grid.md) (grid
values and feels), [D37](D37-Note-Driven-Part-Growth.md) (part growth), [D67](D67-Automatic-Monitoring.md)
(monitoring). It is not part of the D102 drawer (composer, mockup review 2026-11-12): its controls live in
the piano roll tool row.

## Goal

Enter a part note by note (or chord by chord) from a MIDI keyboard with the transport stopped, at a
chosen length, without recording in real time.

## Behaviour (composer interview, 2026-11-12)

- **Mode.** Command *Step input* (Piano Roll) and a **STEP** chip in the piano roll tool row (peacock
  while on). Available with the editor open on a MIDI part, transport stopped and not recording.
  Starting playback or recording, closing the editor or changing the active part turns it off.
- **Cursor = playhead.** Notes are written at the playhead, which moves as steps are entered; a click
  in the ruler moves it as usual. Turning step input on rounds the playhead down to the snap grid and
  into the active part (its start if it was before it).
- **A step.** Keys pressed together form one step (pitch and velocity from the keyboard); when every
  key is up the step's notes are written at the cursor in one undo step and the cursor advances by the
  step length (implementation decision, 2026-11-12: writing at the release keeps a chord one undo step;
  the keys sound through monitoring meanwhile). A key pressed again within the same step is ignored.
- **Controls.** The **STEP** chip follows the Length box in the tool row. While it is on, Length gives
  its place (step entry does not use it, and the row must fit beside the fit buttons; Legato has moved
  into the D102 drawer)
  to the step length menu **1/8 ▾** (1/1 … 1/64; STEP is its caption, so no "Step:" prefix), the triplet and dotted glyph toggles (D102 controls: no text, at
  most one lit, neither = straight; composer, 2026-11-12) and **Velocity: Keyboard ▾** (Keyboard · Fixed, with the fixed value 1–127 in
  the menu); they hide again when it turns off. The step length is its own application setting,
  independent of the Length of drawn notes (D32).
- **Length keys.** While step input is on: *Step length 1/1 … 1/64* (default keys 1–7; otherwise
  1–4 keep the tools), *Step dotted* (default `.`) and *Step triplet* (default T) toggle the feel.
- **Rest** (default →): advance the cursor one step with no note.
- **Back** (default ⌫): remove the last step's notes (or rest) and move the cursor back to its start;
  repeated, it walks back step by step through the steps entered in this step-input session.
- **Tie** (default ⇧→): lengthen the last step's notes by one step and advance the cursor.
- **Velocity**: From keyboard (default) · Fixed [1–127, default 100], from the Velocity menu button.
- **Part.** Notes go into the active part; when the cursor passes its end the part grows (D37); the
  cursor never goes before the part start.
- **Undo.** Each step (notes, rest-free tie, back) is one undo step named *Step input*.
- **Hearing.** The keys sound through the track's usual monitoring (D67); nothing else is played.
- The step keys are context-aware: they run only while step input is on and fall back to their usual
  commands otherwise (shared bindings as in D48).

## MIDI input

The active part's track MIDI input (all inputs when it follows all). A listener on the physical
inputs pushes note-on/off events (pitch, velocity) into a fixed-size lock-free FIFO; the message
thread drains it on the UI timer. No allocation, locking or GUI work on the MIDI thread. A full FIFO
drops the newest events and reports "Step input missed notes." once.

## Commands

*Step input* (toggle), *Step rest*, *Step back*, *Step tie*, *Step length 1/1 … 1/64*, *Step dotted*,
*Step triplet*: registry, Actions list, Commands search, user-assignable keystrokes, live bindings in
the chip tooltip and the drawer legend.

## UI

The STEP chip and its controls in the tool row (above); the status row shows the step state and the
key legend with live bindings ("Step input · 1/8 dotted · cursor 2.3.1 … → rest · ⇧→ tie · ⌫ back"). While on, the playhead in the roll is drawn as the step cursor
(the `accent` playhead plus a translucent `accent` band one step wide). Mockup: https://claude.ai/artifact/5BCECRPQKTsLA6D4ZeugKa,
board 3 (the tool row and the cursor in the roll), revised 2026-11-12.

## Acceptance

Automatic: the FIFO (ordering, overflow report); a chord step written at the cursor and the advance
on the last release; rest, back (several), tie; dotted/triplet lengths; fixed velocity; part growth;
availability (stopped, editor open, MIDI part) and auto-off on play/record; one undo step per step;
commands registered and shared keys falling back when off. GUI check with a physical keyboard and
listening are recorded separately.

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
