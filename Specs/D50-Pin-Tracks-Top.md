# D50 — Pin tracks to the top

Status: CLOSED 2026-10-30 — user acceptance: "perfetto chiudi task". Extends [D27](D27-Track-Folders.md) (folder rows) and [D29](D29-Master-Track.md) (sticky bottom block).

## Interview (2026-10-30)

- A pinned row leaves the scrolling list and sits in a sticky block right under the timeline header, like the bus/FX/master block at the bottom.
- Pinning is document state: saved, undoable, dirties the project.
- Targets: a root track or a whole root folder (with every member and nested folder). A folder member or a nested folder cannot be pinned alone; it follows its folder. Buses, FX returns and master stay in the bottom block.

## Acceptance

- **Pin to top** toggles the selected root tracks, or the selected root folder; the same command unpins. Track menu: "Pin to Top / Unpin from Top"; folder menu: "Pin Folder to Top / Unpin Folder from Top". D17 command with an assignable keystroke, live menu hints, disabled without a valid target.
- Pinned rows keep their list order inside the block. Unpinned rows scroll beneath it; hit testing, resize seams and header controls belong to the block where it covers them.
- Undo/redo, save/reopen keep pins; reopen is clean. A pinned track that joins a folder is no longer pinned on its own.

## Evidence

[History and evidence](../Evidence/D50-Pin-Tracks-Top.md).
