# D13 — Quick track creation

Status: DONE. Depends on D03/D08. Requested 2026-10-25.

## Scope and acceptance

Create a new hybrid track using either a double-click in empty space in the track-header column or a + button immediately below the final track.

- Both gestures use the existing track-creation operation, defaults and Tracktion history. Each activation appends exactly one track and selects it, without modifying existing tracks or parts.
- Double-click applies only to empty track-column space, not existing headers, controls or the arrangement canvas.
- Keep the + button after the final track as tracks are added/deleted and the list scrolls. It must also be available in an empty project, with a keyboard focus target and an accessible Add Track name.
- Undo/redo and save/reopen preserve the new track and its order. Match PRODUCT.md/DESIGN.md.

## Evidence

[History and evidence](../Evidence/D13-Quick-Track-Creation.md).
