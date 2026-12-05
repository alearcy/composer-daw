# D16 — Part context menu

## Scope

Right-click a MIDI part (Control-click no longer does this on the arrangement timeline, [D112](D112-Range-Selection.md)) to select it without opening or moving it and show **Copy**, **Open in Piano Roll**, **Duplicate**, and **Delete**. Preserve existing double-click, track-header and tool gestures, colours, and Tracktion project/history ownership.

- Copy stores an app-local, independent Tracktion clip snapshot; it does not dirty the project or alter undo/redo. It is not a system clipboard/SMF export.
- Open in Piano Roll explicitly opens the existing editor for the captured part.
- Duplicate reuses the existing operation, immediately after the source on its track.
- Delete reuses the existing undoable part removal, including final-part behavior.
- Paste is offered in part menus and when right-clicking empty space on an existing track. Empty-space placement uses the clicked beat rounded down to a quarter; a part menu pastes at that part's start. Paste is disabled until Copy. Each paste remaps Tracktion IDs, retains clip state and local MIDI content, selects the result, and is one undoable transaction. Clipboard lasts for this app session, including document changes.
- Async callbacks capture part/track identities; stale targets must fail rather than act on a different selection. Menu dismissal must not mutate the project. No multi-part selection, cut or audio-part editing. Keyboard shortcuts are specified below.

## Later decisions

Decisions taken during feedback. Where they differ from the text above, they win.

- Part shortcuts, shown in the menu: Copy ⌘C, Open in Piano Roll Return, Duplicate ⌘D, Delete Backspace or forward Delete, Paste ⌘V (on the selected track at the playhead; menu Paste keeps the clicked position). Clicking a part gives it keyboard focus; text fields and the piano roll keep their own editing keys.

## Evidence

[History and evidence](../Evidence/D16-Part-Context-Menu.md).
