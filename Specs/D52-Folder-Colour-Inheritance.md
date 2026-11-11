# D52 — Folder colour inherited by children

Status: CLOSED 2026-10-30 — user acceptance: "perfetto chiudi task". Extends [D22](D22-Track-Colours.md) and [D27](D27-Track-Folders.md).

## Interview (2026-10-30)

- A child track without its own colour shows the colour of its nearest coloured folder (nesting included); a colour set on the track wins. Leaving the folder returns it to its own or the default colour.
- Derived, never written to the child: no extra undo steps, nothing to migrate.

## Acceptance

- Header strip/wash, channel-strip wash, parts, folder miniatures (D51) and piano-roll notes all use the effective colour.
- Recolouring, undoing or resetting a folder or child colour updates every derived surface at once. Reset Track Colour on a child returns to the folder colour.

## Implementation

`ProjectSession::trackColour` walks the folder chain when the track has no colour; `trackHasColour` (own or inherited) drives the header and inspector wash; `trackHasCustomColour` keeps meaning "own colour".

## Evidence

- Automated (2026-10-30): `ArrangementStateChecks::folderColourInheritance` — uncoloured folder, inheritance without writing, own colour wins, nested chain, nearest folder, undo, leaving the folder, reset to folder colour. Full ctest suite green.
- Native GUI gestures: not driven. Listening/hardware: not applicable.
