# D52 — Folder colour inherited by children · evidence

[Specification](../Specs/D52-Folder-Colour-Inheritance.md)

## Implementation

`ProjectSession::trackColour` walks the folder chain when the track has no colour; `trackHasColour` (own or inherited) drives the header and inspector wash; `trackHasCustomColour` keeps meaning "own colour".

## Evidence

- Automated (2026-10-30): `ArrangementStateChecks::folderColourInheritance` — uncoloured folder, inheritance without writing, own colour wins, nested chain, nearest folder, undo, leaving the folder, reset to folder colour. Full ctest suite green.
- Native GUI gestures: not driven. Listening/hardware: not applicable.
