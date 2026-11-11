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

### Implementation

- `Source/ProjectSession.cpp`: `renamePart(identity, name)` rejects a missing part, trims input, rejects blank input, and otherwise opens one `Rename part` undo transaction and calls Tracktion `Clip::setName`. Position, track, length, notes, routing and selection are untouched; `partName(identity)` exposes the current name for views and prefill.
- `Source/Arrangement.cpp`: one persistent single-line native `TextEditor` titled "Part name" in the arrangement timeline, reusing D20's inline-editing surface instead of a dialog. It opens over the part's label, prefilled and selected, follows the part through scrolling/column/height changes, and closes safely if its part disappears.
- Enter or outside focus commits through `ProjectSession::renamePart`; Escape cancels without mutating. Blank input keeps the editor open with validation through the description, tooltip, accessibility notification and app status, and adds no history entry.
- Part context menu order is Copy, Open in Piano Roll, Rename Part..., Duplicate, Delete, Paste. Menu invocation targets the clicked identity even when a different part is selected; the shared command targets the selected part. Existing part shortcuts keep their hints, and the new action shows its live binding.
- `Source/Commands.h`, `Source/MainCommands.cpp`: stable `command::renamePart` in the shared registry ("Rename selected part", Arrangement, default Shift-F2) with Commands search, editable keystroke and availability limited to a valid selected part in a non-text context. No hardcoded shortcut was added; the timeline handler routes keys through the same registry.

### Automated checks

- `cmake --build build-tracktion-matched --target ComposerDAWApp ProjectSessionTests -j 4` — passed with the local Tracktion/JUCE pairing.
- `ctest --test-dir build-tracktion-matched --output-on-failure` — 4/4 passed.
- `Tests/PartRenameChecks.h`: menu label/hint and empty-space availability, existing five part actions, clicked-versus-selected targeting with prefill, Enter trimming, Escape cancel, blank rejection on Enter and on outside focus without mutation or history, long names, isolation of track names/other parts/placement/length/notes/selection, one-step undo/redo, save and reopen, stale identity and deletion during editing, editor reuse, geometry at all five height presets, scrolled-out part revealed next to the fixed column, and a rendered snapshot.
- `Tests/PartRenameChecks.h` (`checkPartRenameCommand`): registry entry, Commands search, non-empty default keystroke, live menu hint, remapped keystroke replacing the old one, palette/shortcut path to the selected part, and disabled invocation without a valid part.
- `Tests/CommandChecks.h` / `Tests/ProjectSessionTests.cpp`: updated principal-action count (59) and part-menu label order regression.
- Rendered snapshot `/tmp/d23-part-rename.png` inspected: the editor sits over the part label at the part's start with the part colour visible underneath. Automated snapshots are not native gesture or VoiceOver evidence.

### GUI launch and gestures

- Rebuilt native app launched with `open`; the foreground process ran at `build-tracktion-matched/ComposerDAWApp_artefacts/Debug/Composer DAW.app/Contents/MacOS/Composer DAW` and quit cleanly afterwards.
- Screen capture and real right-click/Control-click gestures were not available in this environment (`screencapture` failed, no CUA window), so native menu interaction, keyboard focus, long-name fit, compact layouts and VoiceOver remain manual checks.

### Manual check

1. Right-click/Control-click a part that is not selected; choose Rename Part... and confirm the prefilled name, then Enter. Verify no other part or track name changes and that undo/redo work once.
2. Repeat with the keyboard: select a part, press Shift-F2 (or an assigned shortcut), type a name, press Escape; then repeat and click outside to commit.
3. Try a blank name with Enter and with an outside click; the editor stays open with the validation message and the model is unchanged.
4. With Micro and Jumbo tracks and after horizontal scrolling, rename parts near the fixed column and check the editor stays usable; verify VoiceOver reads "Part name", the instructions and the validation message.

### Listening and hardware

Not applicable; no audio behavior changes.
