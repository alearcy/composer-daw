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

### Implementation

- `Source/Arrangement.cpp`: one persistent, single-line native TextEditor in the fixed track column. Double-click, context-menu Rename Track and the existing shared command enter the same editor; no rename dialog.
- Captured Tracktion identities survive selection/refresh. Deletion/reopen closes stale editing safely. Editor geometry follows scrolling, column width and all five height presets without covering controls.
- Enter/outside focus commits through `ProjectSession::renameTrack`; Escape cancels. Tab/Shift-Tab commits and reveals the adjacent track, stopping at either boundary. Blank names retain editing and expose validation through the description, tooltip, accessibility notification and app status.
- Focus-loss commits synchronously: JUCE's deferred focus-loss callback must not close a subsequent Tab destination. Native text keys stay outside arrangement commands. No new command or project schema.

### Automated checks

- `cmake --build build-tracktion-matched --target ProjectSessionTests ComposerDAWApp -j 4` — passed using the local Tracktion/JUCE pairing.
- `ctest --test-dir build-tracktion-matched --output-on-failure` — 4/4 passed.
- `Tests/TrackRenameChecks.h`: shared command/double-click entry, captured/stale targets, selection/refresh, trimming, blank rejection, Enter/Escape/outside focus, forward/backward Tab and boundaries, scrolling, individual undo/redo, save/reopen, all height presets, native Backspace and deletion while editing. Deferred message dispatch is exercised after Tab.
- `Tests/CommandChecks.h`: remapped rename dispatch/search, inline entry and text-context availability; existing command regressions also pass.
- Automated snapshot `/tmp/d20-inline.png` inspected; geometry checks cover Micro through Jumbo. This is not native gesture or VoiceOver evidence.

### GUI launch and gestures

- Rebuilt native app launched via `open -n`; process verified at `build-tracktion-matched/ComposerDAWApp_artefacts/Debug/Composer DAW.app/Contents/MacOS/Composer DAW`.
- User manually verified the feature: “verified, it works, close task.” This records user acceptance and closes D20; individual gesture coverage and dedicated VoiceOver verification were not separately reported.

### Listening and hardware

Not applicable; no audio behavior changes.
