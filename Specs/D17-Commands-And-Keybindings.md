# D17 — Commands, editable shortcuts and quick search

## Acceptance

- Main discrete actions have stable command IDs, default keyboard shortcuts, context-aware availability, and one shared registry. Keep Tracktion as project/history authority.
- A Spotlight-style app-local palette opens with Command-Shift-P on macOS, Control-Shift-P elsewhere. Search names/categories/descriptions, use Up/Down, select and Return to run; Escape or an outside click dismisses. Show current shortcuts and unavailable actions. Preserve the invoking editing context.
- A Keyboard shortcuts window uses JUCE's mapping editor for assignment, removal, conflict reassignment and reset. Save per-user mappings atomically in `keybindings.xml` beside the existing app settings; restore next launch. Defaults remain available when settings are malformed, without overwriting that file automatically.
- Part/track popup shortcut columns and principal button tooltips reflect current bindings. Original hardcoded part and note action keys must not remain active after remapping.
- Preserve track-vs-part-vs-note deletion, native text editing, existing gestures and unsaved-document prompts. Unavailable actions cannot run through search or keys.
- Scope: document/history, transport/record/monitor, audio/plugin settings and instrument actions, MIDI exchange, track creation/rename, part creation/movement and focused editing, piano-roll tools/add-note/select-all/inspector, editor visibility and zoom. Parameter entry, device/plugin choices, note nudge/resize and traversal gestures remain their existing controls; no macros, chords, OS-global hotkey, audio-thread or scheduling changes.

## Implementation

Registry and palette: `Source/Commands.*`; 40 app command definitions: `Source/MainCommands.cpp`. JUCE's `ApplicationCommandManager` and `KeyPressMappingSet` own command metadata/mappings; its native `KeyMappingEditorComponent` supplies assignment/removal, reassignment confirmation and reset. Command IDs are stable, and the saved XML contains differences from defaults, allowing future commands to acquire their defaults without losing overrides.

The **Commands...** and **Keyboard...** buttons sit in the upper application toolbar. They remain available if the user removes the shortcuts for search or configuration. The palette is a top-centred ivory panel over a dimmed editor, with a large focused search field, scrollable results, live shortcut hints, disabled states and an explicit Parts/Tracks/Piano Roll context footer. Tab remains inside search; project shortcuts do not leak through the overlay. Dismissal restores prior focus. A command is checked again for availability at invocation.

Search matches all case-insensitive query words across action name, category and description, with exact/prefix name matches and available actions ranked first. The same focused Duplicate/Delete commands act on parts, tracks or notes; no second project/history model is introduced. Undo/redo preserve the originating editing surface. Part/track/instrument popup hints, button tooltips and piano-roll keyboard help read the live mappings. Native text-editing shortcuts stay local. Palette navigation keys and existing musical gestures remain contextual interactions, not separate configurable actions.

### Default shortcuts

`Cmd` below means Command on macOS and Control elsewhere. All can be changed or removed in **Keyboard...**; a reassigned key belongs to one command. Native text fields retain their own editing keys while typing.

| Action | Default |
| --- | --- |
| Search actions / configure shortcuts | Cmd-Shift-P / Cmd-Alt-K |
| New / open / save / save as | Cmd-N / Cmd-O / Cmd-S / Cmd-Shift-S |
| Undo / redo | Cmd-Z / Cmd-Shift-Z |
| Play-stop / stop / go to start | Space / Shift-Space / Home |
| Record MIDI / toggle monitor | R / M |
| Audio settings | Cmd-comma |
| Choose instrument / discover plugins | Cmd-I / Cmd-Alt-I |
| Instrument editor / remove instrument | Cmd-Alt-E / Cmd-Alt-Backspace |
| Import / export MIDI | Cmd-Shift-I / Cmd-Shift-X |
| Add track / rename track | Cmd-Shift-T / F2 |
| Add part / apply part position and track | Cmd-Alt-N / Cmd-Alt-M |
| Copy part / open part / duplicate selection | Cmd-C / Return / Cmd-D |
| Delete selection / paste part at playhead | Backspace or Delete / Cmd-V |
| Select all notes / add note / focus inspector | Cmd-A / N / F6 |
| Toggle / close MIDI editor | Cmd-E / Cmd-Shift-E |
| Arrangement select / draw | V / B |
| Piano-roll select / draw | 1 / 2 |
| Piano-roll zoom in / out | Cmd-plus or Cmd-equals / Cmd-minus |

## Evidence

- Build: `cmake --build build-tracktion-matched -j 4` passed against the existing local Tracktion/JUCE pairing. No dependency checkout was modified.
- Automated tests: `ctest --test-dir build-tracktion-matched --output-on-failure` passed **4/4**. `Tests/CommandChecks.h` extends the session gate with all 40 default bindings/no collisions, case-insensitive multi-token search and no matches, disabled command/key invocation, remapping and removal of old hardcoded part/note keys, native reassignment API semantics, reset, immediate-close persistence, app restart, malformed settings preservation, failed-write preservation, palette execution/context retention/navigation/dismissal, blocked background shortcuts, native text-editing protection, focused note and track deletion, and live popup/tooltip hints.
- Rendered UI: `ProjectSessionTests --render-commands /tmp/daw-d17-renders` passed. Inspected palette renders at 1040 and 1440 pixels wide and the 720×520 native shortcut editor. The render test waits for JUCE TreeView's asynchronous layout and checks that the native command rows are populated. Images are `/tmp/daw-d17-renders/palette-1040.png`, `palette-1440.png`, and `keyboard.png`. These are component renders, not screenshots of a launched app.
- GUI launch: not performed. Real keyboard input/focus restoration, shortcut assignment/conflict dialogs, minimum-window use and VoiceOver remain manual acceptance. The app was not restarted over the user's running session.
- Other platforms: defaults use JUCE's platform command modifier; Windows/Linux builds and physical keyboard layouts were not tested.
- Listening: not applicable to this command/UI task.
- Hardware/timing: not applicable; transport commands invoke the existing UI operations. No new DSP, scheduling or audio-thread code.

## Manual acceptance

1. Reopen the rebuilt app. Use Command-Shift-P, type **Add track**, select with arrows and press Return. Check search from both arrangement and piano roll; Escape/outside click should only dismiss and restore focus.
2. Search **duplicate**, **delete**, **audio**, and **keyboard**. Confirm current context and unavailable commands, and check note-vs-part-vs-track targeting. Typing/Backspace in a numeric field must still edit text.
3. Open **Keyboard...**. Change Duplicate to another key; confirm the old key stops working, the new key works for parts and notes, and popup/tooltip hints update.
4. Assign an already-used key and test Cancel/reassignment, remove a binding, then use **reset to defaults**. Search remains reachable via **Commands...** even if its shortcut is removed.
5. Change a binding, close and reopen the app, and confirm persistence. Check real modifier keys, keyboard navigation, the native dialog and VoiceOver. Listening/hardware proof is not required for this task.
