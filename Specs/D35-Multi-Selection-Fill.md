# D35 — Multi-selection note fill

Status: implemented 2026-10-28; automatic checks and build recorded below. Native GUI acceptance
remains the composer's separate evidence.

## Requirement (composer, 2026-10-28)

With the pointer/Select tool in the MIDI editor, every note in a multiple selection must show the
selection colour, not only the primary note.

## Cause

The note renderer kept the track colour for selected notes and drew the multi-selection outline in
that same colour, so the outline was invisible. Only the primary note used a foreground-coloured
outline and the two handles, which made a multi-selection look like a single selected note.

## Behaviour

- Every selected note is filled with `palette::selection` (the oxblood selection role), not with its
  track colour, and carries a foreground outline. The pitch label uses the readable foreground of that
  fill.
- The primary note keeps the two resize handles; the other selected notes have the same selection fill
  and outline without handles.
- Unselected notes keep their track colour. Velocity bars keep their track colour; this task changes
  note selection only.
- Transient Paint/Draw/recording previews keep their display-only role.
- The kit's `NoteState::selected` and `NoteState::primary` fill with `colours::oxblood`; the app's
  canvas mirrors it. `UI/DESIGN.md`, its Impeccable sidecar and the D22 colour note record the change.

## Out of scope

- Arrangement part selection, velocity-lane selection fill, selected-note track-colour inheritance, and
  a new user-adjustable selection colour.
- Native gesture, VoiceOver, listening, Release and Windows acceptance.

## Validation

2026-10-28, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

Automatic evidence:

- `rtk cmake --build build-tracktion-matched --parallel 6` succeeded and
  `rtk ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4.
- `rtk cmake --build build-style-kit --parallel 6` succeeded and
  `rtk ctest --test-dir build-style-kit --output-on-failure` passed 1/1.
- `Tests/ChromeAndToolsChecks.h::checkMultiSelectionFill` renders two shift-selected notes at
  different pitches and samples both fills as the selection colour; a third unselected note keeps the
  track colour.
- `Tests/TrackColourChecks.h` now samples a selected note as the selection fill instead of its track
  colour.
- `UI/ComposerStyleKit/Tests/StyleTests.cpp` checks that a selected note's fill pixel is
  `colours::oxblood`.

Not claimed: native gestures, VoiceOver, listening, Release and Windows. The composer's GUI acceptance
is separate.
