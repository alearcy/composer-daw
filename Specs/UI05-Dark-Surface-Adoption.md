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

## Validation

2026-10-26: `rtk cmake --build build-tracktion-matched --parallel 4` succeeded for the app, `ProjectSessionTests`, `TransportTests`, `TracktionProbe` and `ComposerEditing`. `rtk ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4 (MidiEditing, ProjectSession, Transport, TracktionFeasibility). The kit's own suite stayed green (1/1).

Rendered regression checks now run against the dark palette: header strips show track colours, part fills keep their track colour when selected, velocity keeps the track colour with the selection on its handle, a reset header returns to the neutral panel surface, a moved part adopts the destination colour and undo restores it, and the default track colour must equal `composer::style::colours::tracks[0]`. Test expectations were updated only where they encoded the removed ivory/darkened-selection visuals. Native renders from those checks (`/tmp/d22-colours.png`, `/tmp/d22-roll-colours.png`) were inspected: dark window, arrangement, track column, ruler, grid, notes and velocity lane, with readable labels.

Not claimed: GUI gestures, keyboard traversal, VoiceOver, plugin windows, listening, hardware, real-time or Windows. The user performs GUI acceptance separately.
