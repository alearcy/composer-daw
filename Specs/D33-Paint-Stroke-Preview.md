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

## Evidence

[History and evidence](../Evidence/D33-Paint-Stroke-Preview.md).
