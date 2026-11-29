# D17 — Commands, editable shortcuts and quick search

## Acceptance

- Main discrete actions have stable command IDs, default keyboard shortcuts, context-aware availability, and one shared registry. Keep Tracktion as project/history authority.
- A Spotlight-style app-local palette opens with Command-Shift-P on macOS, Control-Shift-P elsewhere. Search names/categories/descriptions, use Up/Down, select and Return to run; Escape or an outside click dismisses. Show current shortcuts and unavailable actions. Preserve the invoking editing context.
- A Keyboard shortcuts window uses JUCE's mapping editor for assignment, removal, conflict reassignment and reset. Save per-user mappings atomically in `keybindings.xml` beside the existing app settings; restore next launch. Defaults remain available when settings are malformed, without overwriting that file automatically.
- Part/track popup shortcut columns and principal button tooltips reflect current bindings. Original hardcoded part and note action keys must not remain active after remapping.
- Preserve track-vs-part-vs-note deletion, native text editing, existing gestures and unsaved-document prompts. Unavailable actions cannot run through search or keys.
- Scope: document/history, transport/record/monitor, audio/plugin settings and instrument actions, MIDI exchange, track creation/rename, part creation/movement and focused editing, piano-roll tools/add-note/select-all/inspector, editor visibility and zoom. Parameter entry, device/plugin choices, note nudge/resize and traversal gestures remain their existing controls; no macros, chords, OS-global hotkey, audio-thread or scheduling changes.

## Manual acceptance

1. Reopen the rebuilt app. Use Command-Shift-P, type **Add track**, select with arrows and press Return. Check search from both arrangement and piano roll; Escape/outside click should only dismiss and restore focus.
2. Search **duplicate**, **delete**, **audio**, and **keyboard**. Confirm current context and unavailable commands, and check note-vs-part-vs-track targeting. Typing/Backspace in a numeric field must still edit text.
3. Open **Keyboard...**. Change Duplicate to another key; confirm the old key stops working, the new key works for parts and notes, and popup/tooltip hints update.
4. Assign an already-used key and test Cancel/reassignment, remove a binding, then use **reset to defaults**. Search remains reachable via **Commands...** even if its shortcut is removed.
5. Change a binding, close and reopen the app, and confirm persistence. Check real modifier keys, keyboard navigation, the native dialog and VoiceOver. Listening/hardware proof is not required for this task.

## Evidence

[History and evidence](../Evidence/D17-Commands-And-Keybindings.md).
