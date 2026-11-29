# UI05 — Dark surface adoption

## Scope

Make the running DAW paint the Composer style kit instead of the D02 ivory palette, without changing editing, routing, history or persistence:

- `CMakeLists.txt` imports `UI/ComposerStyleKit` and links `Composer::Style` to the app and to every test target that compiles UI sources.
- `Source/ComposerTheme.h` becomes a thin role adapter over `composer::style`: `background`, `surface`, `canvas`, `field`, `text`, `secondary`, `disabled`, `accent`, `content`, `selection`, `danger`, `divider`, `grid`, `barLine`, `cap`, plus `foregroundOn(fill)` and `applyComposerLookAndFeel(style::LookAndFeel&)`. No app file paints a literal colour any more.
- `MainComponent` owns `composer::style::LookAndFeel`; dialogs, menus, the command search, the keybindings editor and the audio-settings panel inherit it explicitly as before.
- Arrangement, piano roll, ruler, velocity lane, command search, status line and window background paint the dark roles. The default track colour becomes the kit's peacock.
- Selection keeps an arrangement part's colour and adds an outline/handle; selected notes take the selection fill (D35); the recording preview becomes oxblood with a danger outline; the playhead uses the accent.

Explicitly not in this task (kept as separate work): the kit roll painters (semitone keybed, tiered grid, lane stack), user-addable CC lanes ([D28](D28-MIDI-Controller-Lanes.md)), the full channel-strip inspector ([D25](D25-Track-Inspector.md)), and moving the window geometry onto `layoutWorkspace`.

## Invariants

- One model/history (Tracktion) and one command registry; no behavior change in this task.
- No second palette, no light-theme residue in a live surface.
- Native text editing, keyboard navigation, menus and dialogs keep their behavior.
- Selection is never signalled by replacing a track colour.

## Evidence

[History and evidence](../Evidence/UI05-Dark-Surface-Adoption.md).
