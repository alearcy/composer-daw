# D51 — Folder content thumbnails, dimmed · evidence

[Specification](../Specs/D51-Folder-Thumbnails.md)

## Implementation

`Arrangement::Timeline::paintFolderThumbnails`: kit `folderPartBounds` per part over the folder stripe, fill at 45 % of the track colour; segments only, no notes (revised 2026-10-31 at user request). No model, command or persistence change.

## Evidence

- Automated (2026-10-30): `ArrangementStateChecks::folderThumbnails` samples rendered pixels — each member's part in its own band, empty elsewhere, dimmed against the track colour, still shown when collapsed. Render: `d51-folder-thumbnails.png`, inspected.
- Native GUI gestures: not driven. Listening/hardware: not applicable.
