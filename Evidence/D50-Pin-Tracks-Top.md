# D50 — Pin tracks to the top · evidence

[Specification](../Specs/D50-Pin-Tracks-Top.md)

## Implementation

- `composerPinnedTop` track property and `pinnedTop` FOLDER attribute; `ProjectSession::pinnedTop`, `folderPinnedTop`, `setPinnedTop` (one transaction, validation before mutation).
- `Arrangement::Timeline::rebuildRows` stable-partitions rows whose root is pinned to the front (`topEnd`); `top()` lays them at the visible top; `rowAt`/`edgeAt` give the block priority; `paint` draws the content twice — outside the block, then clipped to the block with only pinned rows — so scrolled parts never show through. Controls of rows under the block are hidden.
- Command `pinToTop` (appended id).

## Evidence

- Automated (2026-10-30): `ctest --test-dir build-tracktion-matched` → `Tests/ArrangementStateChecks.h::pinToTop` covers member/master rejection, folder and track pin, row order, sticky geometry while scrolled, hit testing, undo/redo, save/reopen, folder join; CommandChecks counts the new action. Render: `--render-commands <dir>` → `d50-pinned-top.png`, inspected.
- Native GUI gestures: not driven. Listening/hardware: not applicable.
- Revision 2026-10-30 (user review): seams of rows scrolled under the block showed through it; the block now paints only pinned seams (pixel check added), and its bottom edge is a 2 px brighter seam.
- Limits: dragging a track into the block reorders it but does not pin it; scroll-into-view does not account for the block.
