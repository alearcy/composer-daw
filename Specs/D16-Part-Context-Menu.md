# D16 — Part context menu

## Scope

Right-click (or macOS Control-click) a MIDI part to select it without opening or moving it and show **Copy**, **Open in Piano Roll**, **Duplicate**, and **Delete**. Preserve existing double-click, track-header and tool gestures, colours, and Tracktion project/history ownership.

- Copy stores an app-local, independent Tracktion clip snapshot; it does not dirty the project or alter undo/redo. It is not a system clipboard/SMF export.
- Open in Piano Roll explicitly opens the existing editor for the captured part.
- Duplicate reuses the existing operation, immediately after the source on its track.
- Delete reuses the existing undoable part removal, including final-part behavior.
- Paste is offered in part menus and when right-clicking empty space on an existing track. Empty-space placement uses the clicked beat rounded down to a quarter; a part menu pastes at that part's start. Paste is disabled until Copy. Each paste remaps Tracktion IDs, retains clip state and local MIDI content, selects the result, and is one undoable transaction. Clipboard lasts for this app session, including document changes.
- Async callbacks capture part/track identities; stale targets must fail rather than act on a different selection. Menu dismissal must not mutate the project. No multi-part selection, cut or audio-part editing. Keyboard shortcuts are specified below.

## Validation

- Build: `cmake --build build-tracktion-matched -j 4` passed using the local Tracktion/JUCE pairing. App and all test binaries rebuilt.
- Automated checks: `ctest --test-dir build-tracktion-matched --output-on-failure` passed **4/4**. Expanded `ProjectSessionTests` covers menu labels, non-mutating Copy, independent snapshot/content and destination placement, one-step paste/duplicate/delete undo and redo, invalid paste preserving redo, captured selection, stale part/track rejection, right-click hit testing including horizontal scroll, dismissal without movement, and empty-space popup without drawing.
- GUI launch: not performed. Native visual inspection, real right-click/Control-click menu selection, final-part editor closure and VoiceOver remain manual checks; synthetic input is not GUI acceptance.
- Listening: not applicable; no playback/DSP changes.
- Hardware: not applicable; no routing/timing changes.

### Manual check

1. With two parts, right-click the non-selected part. Check selection, menu labels, and that the editor stays closed; dismiss and confirm nothing moved.
2. Copy, change the source's notes, then right-click empty space on another track and Paste. Verify original copied notes and independent editing; undo/redo once.
3. Open in Piano Roll on another part. Verify that exact part opens. Close it, Duplicate and Delete through the menu, then undo/redo.
4. Repeat after horizontal scrolling and with Control-click. Delete the final part and confirm the editor closes; Undo restores it. Check popup navigation with keyboard/VoiceOver.

User acceptance: the user confirmed the menu and keyboard behavior works perfectly before requesting D17. This is user-provided manual acceptance, separate from automated and rendered checks.

## Keyboard shortcuts follow-up

Every action now shows its platform-specific shortcut in the popup's right-hand shortcut column, generated from the same key definitions used by the timeline handler.

| Action | macOS shortcut |
| --- | --- |
| Copy | Command-C |
| Open in Piano Roll | Return |
| Duplicate | Command-D |
| Delete | Backspace or forward Delete |
| Paste | Command-V |

Clicking a part gives the arrangement timeline keyboard focus and targets part actions. Header selection keeps track Delete/Backspace behavior; Shift-range selection is unchanged. A newly drawn, duplicated or pasted part remains the keyboard target. Part-menu clicks also establish part focus. Text editors and the piano roll keep their existing editing shortcuts; no global part shortcut interception was added. Keyboard Paste inserts on the selected track at the playhead, rather than the last menu location. Context-menu Paste retains its clicked-position behavior.

Validation: app and `ProjectSessionTests` rebuilt successfully with `cmake --build build-tracktion-matched --target ComposerDAWApp ProjectSessionTests -j 4`; full CTest passed **4/4**. Regression tests exercise every key, both delete variants, final-part deletion, paste track/playhead placement, undo, rejected extra modifiers, preserved header deletion and text-field Backspace, and non-empty menu shortcut descriptions. GUI launch/real keyboard gestures and visual shortcut-column inspection were not performed; listening and hardware remain not applicable.

Manual follow-up: click a part and try every shortcut above; compare each with its displayed menu hint. Repeat with the piano roll open, then focus notes/text fields and verify their own editing is unchanged.
