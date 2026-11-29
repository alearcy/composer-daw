# D20 — Inline track renaming and Tab navigation · evidence

[Specification](../Specs/D20-Inline-Track-Renaming.md)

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
