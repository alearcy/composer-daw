# D33 — Paint stroke preview

Status: implemented 2026-10-28; automatic check and build recorded below. Native GUI acceptance remains
the composer's separate evidence.

## Scope

- While the pointer is down and moving across the note grid with Paint, every note the stroke has
  crossed is painted immediately.
- The stroke is still a preview until release: the Tracktion notes, undo history, velocity lane and
  arrangement previews change once, on release, as one transaction.
- Draw and single-note previews keep their current behaviour.

## Root cause

`PianoRoll::visibleNotes()` merged preview notes by `NoteEdit::identity`. A Paint stroke creates many
transient notes with no identity, and two invalid `juce::ValueTree`s compare equal; each new preview
replaced the previous one. The canvas therefore painted only the last painted note until the stroke
was committed.

## Behaviour

- A preview with a valid identity (move/resize) still replaces the committed note it edits.
- A preview without identity is appended, so Draw has one transient note and Paint has the whole run.
- The ghost remains display-only; release is still the only model mutation.

## Validation

2026-10-28, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `rtk cmake --build build-tracktion-matched --parallel 6` succeeded and
  `rtk ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4.
- `Tests/ChromeAndToolsChecks.h::checkPaintPreview` starts a Paint stroke with one-cell notes,
  verifies that the model is still empty (the stroke is a preview), verifies that note pixels are
  painted at the first and last crossed cells before release, then verifies that release commits
  the run.
- The existing Paint/Erase transaction checks still pass: one undo removes the whole run, redo restores
  it, and Paint never changes the armed tool.

Not claimed: native gestures, VoiceOver and listening. The composer's GUI acceptance is separate.
