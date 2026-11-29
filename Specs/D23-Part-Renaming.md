# D23 — Rename parts from their context menu

## Status

DONE — implementation and automated evidence recorded 2026-10-25. Native gesture and VoiceOver checks remain manual.

Depends on D16/D17.

## Acceptance

- Add **Rename Part...** to the part context menu, targeting the right-clicked part even if a different part was previously selected. Show its current displayed name for editing.
- Enter/confirm applies a trimmed, nonblank name; Escape/Cancel leaves it unchanged. Reject blank input without mutating the model. Inline part editing is not required by this task; choose a consistent accessible editing surface during implementation.
- Update arrangement labels and any other existing views of the part name. Renaming a part must not rename its track or other parts, open the piano roll implicitly, move/resize content or alter notes, audio, routing or selection semantics.
- Commit through the existing Tracktion clip model/history in one undoable transaction. Keep the part identity stable while editing and handle deletion safely. Save/reopen and undo/redo preserve the result.
- Retain existing Copy, Open in Piano Roll, Duplicate, Delete and Paste actions, including context-aware availability and live shortcut hints.

## Actions and shortcuts

Register **Rename Part** in D17's shared registry, Actions/keyboard configuration and Commands search with a user-assignable keystroke. Palette/shortcut invocation targets the selected part; menu invocation targets its clicked part. Disable when no valid part exists and preserve native text editing. Do not introduce a conflicting hardcoded binding.

## Validation required

- Automated: clicked-versus-selected and stale target, prefill, trim/blank rejection, confirm/cancel, isolation from track/other-part names and content, undo/redo, persistence, existing context-menu actions and command discovery/remapping.
- GUI launch and gestures: right-click/Control-click rename, keyboard invocation, editing focus, cancellation, long names, compact track layouts and accessibility.
- Listening/hardware: not applicable. No audio behavior changes.

## Evidence

[History and evidence](../Evidence/D23-Part-Renaming.md).
