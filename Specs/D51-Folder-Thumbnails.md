# D51 — Folder content thumbnails, dimmed

Status: CLOSED 2026-10-30 — user acceptance: "perfetto chiudi task". Extends [D27](D27-Track-Folders.md); painter contract from [UI04](UI04-Track-Identity-And-State.md) (`folderPartBounds`, band merging).

## Interview (2026-10-30)

- A folder row's timeline stripe always shows its members' parts, open or collapsed, as dimmed miniatures in each member's track colour, with note previews when a band is tall enough.
- Read-only: not hit-tested, not selectable, no duplicate model objects.

## Acceptance

- One band per member (nested folders included, `folderTracksDeep` order); bands merge when members outnumber 3-pixel bands. Parts align with the timeline at every zoom and scroll; miniatures never paint over member rows.
- Applies to visual and bus folder rows, in the sticky D50 block too.

## Evidence

[History and evidence](../Evidence/D51-Folder-Thumbnails.md).
