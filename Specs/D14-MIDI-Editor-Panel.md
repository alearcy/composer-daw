# D14 — MIDI editor panel and independent tools

## Behavior

- The MIDI editor starts closed. Creating or selecting a part does not open it.
- Double-clicking a MIDI part opens the selected part. The top-right **X** closes the editor using the same action as the bottom toggle. The bottom **MIDI Editor** button toggles the panel; it is disabled without a selected part.
- Drag the horizontal handle above the editor to change its height. Bounds preserve usable arrangement and editor space. Closing retains the chosen height during this app session.
- Sequencer **Select / Draw** and piano-roll **Seleziona / Disegna** have independent state. MIDI tools, snap, note length and zoom live inside the editor panel.
- Sequencer Select selects/moves parts; Draw clicks in empty track space create 16-quarter parts at whole-quarter positions through the existing Tracktion operation. Existing parts remain selectable/movable in either mode.
- Losing the selected part closes the panel. Undo/refresh does not implicitly reopen it. Visibility and height are view state, not saved project data.

## Later decisions

Decisions taken during feedback. Where they differ from the text above, they win.

- A close (X) button at the top right of the editor toolbar, "Close MIDI editor".

## Evidence

[History and evidence](../Evidence/D14-MIDI-Editor-Panel.md).
