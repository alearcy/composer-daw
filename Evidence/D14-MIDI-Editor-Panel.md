# D14 — MIDI editor panel and independent tools · evidence

[Specification](../Specs/D14-MIDI-Editor-Panel.md)

## Validation — 2026-10-25

- Build: matched Tracktion/JUCE Debug build passed.
- Automated: CTest 4/4 passed. Added component checks for initial/explicit/closed visibility, refresh, divider dragging, independent arrangement controls, part double-click and Draw creation without opening. Existing arrangement/history/persistence checks passed.
- Native GUI: launched app; bottom toggle opened/closed the panel; part double-click opened it; divider drag reduced height; sequencer Draw and MIDI Select remained simultaneously active; + Parte left the closed editor closed. Inspected panel screenshot.
- Listening/hardware: not tested; this task changes UI and uses existing Tracktion editing operations.
- Manual composer acceptance and VoiceOver review remain pending. No next roadmap task started.

## Close button follow-up — 2026-10-25

Added a top-right X inside the editor toolbar, with accessible title and tooltip **Close MIDI editor**. It closes the panel and synchronises the bottom toggle. Matched Debug build and CTest 4/4 passed, including close-button visibility and toggle synchronisation. Native GUI gesture for this follow-up was not repeated.
