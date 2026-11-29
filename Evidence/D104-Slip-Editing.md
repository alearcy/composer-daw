# D104 — Slip editing: slide a part's content inside fixed edges · evidence

[Specification](../Specs/D104-Slip-Editing.md)

## Implementation

- `ProjectSession::slipLimits` / `slipParts` (`Source/ProjectSessionSlip.cpp`): one transaction; audio sets the
  offset with the same time range; MIDI uses `moveAllBeatPositions`, `takes::shift`, `directions::shifted`
  (preflighted) and `moveRegionAutomation`. No crossfade reconciliation is needed: the edges do not move.
- Arrangement timeline: `SlipDrag`, `slipBodyAt`, `updateSlipHover` (mouse move and modifier changes; Shift
  mid-drag re-snaps at once), `slippedView` / `slippedNotes` for the in-part preview, `paintSlipOverlay` for the
  snap line and chip.
- Tests: `ProjectSessionTests --slip` (session) and `--slip-ui [renders]` (window); ctest `SlipSession`, `SlipUI`.
