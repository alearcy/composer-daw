# D14 — MIDI editor panel and independent tools

## Behavior

- The MIDI editor starts closed. Creating or selecting a part does not open it.
- Double-clicking a MIDI part opens the selected part. The top-right **X** closes the editor using the same action as the bottom toggle. The bottom **MIDI Editor** button toggles the panel; it is disabled without a selected part.
- Drag the horizontal handle above the editor to change its height. Bounds preserve usable arrangement and editor space. Closing retains the chosen height during this app session.
- Sequencer **Select / Draw** and piano-roll **Seleziona / Disegna** have independent state. MIDI tools, snap, note length and zoom live inside the editor panel.
- Sequencer Select selects/moves parts; Draw clicks in empty track space create 16-quarter parts at whole-quarter positions through the existing Tracktion operation. Existing parts remain selectable/movable in either mode.
- Losing the selected part closes the panel. Undo/refresh does not implicitly reopen it. Visibility and height are view state, not saved project data.

## Validation — 2026-10-25

- Build: matched Tracktion/JUCE Debug build passed.
- Automated: CTest 4/4 passed. Added component checks for initial/explicit/closed visibility, refresh, divider dragging, independent arrangement controls, part double-click and Draw creation without opening. Existing arrangement/history/persistence checks passed.
- Native GUI: launched app; bottom toggle opened/closed the panel; part double-click opened it; divider drag reduced height; sequencer Draw and MIDI Select remained simultaneously active; + Parte left the closed editor closed. Inspected panel screenshot.
- Listening/hardware: not tested; this task changes UI and uses existing Tracktion editing operations.
- Manual composer acceptance and VoiceOver review remain pending. No next roadmap task started.

## Close button follow-up — 2026-10-25

Added a top-right X inside the editor toolbar, with accessible title and tooltip **Close MIDI editor**. It closes the panel and synchronises the bottom toggle. Matched Debug build and CTest 4/4 passed, including close-button visibility and toggle synchronisation. Native GUI gesture for this follow-up was not repeated.
