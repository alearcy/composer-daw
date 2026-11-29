# D36 — Separate Paint and Draw note lengths

Status: implemented 2026-10-28; automatic check and build recorded below. Native GUI acceptance
remains the composer's separate evidence.

## Requirement (composer, 2026-10-28)

Paint must use the **Durata** value for every inserted note, not the last length used. Switching from
Paint back to Draw must use the last length used by Draw.

## Behaviour

- Draw owns a session-local `drawLastLength`: a Draw drag/click updates it and the next Draw insertion
  uses it. Snap and Durata changes reset it to the explicit seed.
- Paint always reads the explicit Durata seed (`noteLength`); it never reads or writes
  `drawLastLength`. A Paint stroke therefore cannot change the length Draw will use.
- The Draw/Paint ghost and the `N` insert command use the proposal of the currently armed tool.
- New/open document clears the Draw memory; the Durata seed remains the visible editor setting.
- The first Draw proposal remains the current Durata value until a Draw insertion exists.

## Out of scope

- Saving the Draw length in the document, a per-part length memory, and changing Paint's Durata
  semantics.
- Native gesture, VoiceOver, listening, Release and Windows acceptance.

## Evidence

[History and evidence](../Evidence/D36-Paint-Draw-Length-Memory.md).
