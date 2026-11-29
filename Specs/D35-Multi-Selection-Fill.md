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

## Evidence

[History and evidence](../Evidence/D35-Multi-Selection-Fill.md).
