# D20 — Inline track renaming and Tab navigation

## Status

DONE — implementation, automated checks and user acceptance complete. User verified that it works and requested closure. Dedicated VoiceOver verification was not separately reported.

## Acceptance

- Double-clicking the track name starts inline editing in that header, prefilled with its current displayed name. It must not open a popup or trigger track creation, resizing or part editing.
- **Rename Track** in the context menu, Track menu and existing rename command opens the same inline editor, replacing the old rename dialog.
- Enter commits; Escape cancels the current edit. Tab commits and starts editing the next track name in arrangement order; Shift-Tab goes to the previous track. Scroll the destination into view. At either end, commit and leave editing without creating tracks or wrapping.
- Clicking outside commits a valid name. Trim outer whitespace and reject blank names without mutating the model or advancing to another track; keep editing with accessible validation feedback.
- Each committed rename is one Tracktion undo transaction. Keep a stable target identity during selection changes; safely close the editor if its track disappears. Update every displayed track name and preserve save/reopen behavior.
- Keep inline text legible and usable at every D18 height, including Micro. Native text selection, clipboard and editing keys must not invoke musical commands.

## Actions and shortcuts

Reuse the stable D17 Rename Track command and its editable binding. It must remain in Actions/keyboard configuration and Commands search, with context-aware availability and live menu hints. Tab/Shift-Tab are contextual text-editing navigation, not global commands.

## Validation required

- Automated: shared entry points, correct/stale target, trimmed/blank names, commit/cancel, Tab/Shift-Tab boundaries, deletion during editing, undo/redo, persistence and command/remapping regressions.
- GUI launch and gestures: native double-click, context-menu rename without a popup, consecutive Tab edits, scrolling, compact heights, keyboard focus and accessibility.
- Listening/hardware: not applicable. No audio behavior changes.

## Evidence

[History and evidence](../Evidence/D20-Inline-Track-Renaming.md).
