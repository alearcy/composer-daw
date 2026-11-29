# D08 — Hybrid tracks and VST3/AU instruments

Status: DONE — user confirmed completion on 2026-10-25. Depends on D07. Stop after D08.

## Scope

- Keep Tracktion AudioTrack as the single track type, capable of holding MIDI and audio clips together. Preserve mixed content on save/open without adding audio editing UI.
- Discover installed VST3 and macOS AU instruments, load one on a selected track, open its editor, replace/remove it and retain its state in the project.
- Use Tracktion's plugin chain, routing and history. Instrument tracks render MIDI to the configured audio output without requiring an external MIDI destination. External MIDI tracks retain their own route; Play must not overwrite all routes as D04 currently does.
- Enable the native JUCE host formats consistently across engine/app/test targets. Keep the matched dependency checkout and global JUCE unchanged.
- Preserve missing-plugin identity/state with a clear recovery message; failed loading or replacement must retain the previous instrument and project. Persist plugin parameter/editor changes correctly and protect unsaved work.

## Acceptance

Load an installed VST3 and an AU instrument in turn, edit/play the same MIDI passage, hear it through the selected device and channels, and save/reopen with instrument sound/state intact. Verify two independent instrument tracks and an external MIDI track together; stop, seek, destination changes and project replacement must release notes safely. Verify mixed MIDI/audio clip persistence with a test fixture, while audio import/editing stays deferred to D05.

Record build/tests, GUI/plugin-editor gestures, listening and physical routing/timing separately. This task does not establish CLAP support; D09 is required. No bundled plugins, effects browser, recording or audio editing.

## Manual acceptance

1. Select a track using Traccia or its timeline row, including an empty track. Use Instrument > Discover plugins... to scan installed VST3 and Audio Unit formats. Load a VST3 instrument, open its editor, choose a sound, and play/edit a passage. Confirm sound through the device and channels selected in Audio settings. Repeat with an AU instrument.
2. Save, change a plugin parameter, immediately choose New/Open/Quit and confirm the unsaved-change prompt. Cancel, save, then reopen; confirm sound and state. Replace and remove the instrument; verify undo/redo.
3. Use two different instruments on separate tracks and Track MIDI on a third track. Play all three; confirm independent routes and sound. Stop, seek, change the MIDI destination, remove/undo an instrument and replace the project while notes and sustain are held; confirm no stuck notes or unexpected sound. Include immediate Play after loading/replacing/undo, without waiting.
4. Open a copy while its plugin is unavailable: confirm the recovery message, save/reopen without losing state, then reinstall/reopen or explicitly replace it. Test failed replacement while a working instrument is loaded.
5. Confirm mixed MIDI/audio persistence with existing fixtures; audio import/editing stays deferred. Check keyboard access, native plugin-window close/resize and the minimum app window separately.

On 2026-10-25 the user stated “D08 completed, work on next task”; D08 was moved to DONE on that basis. This acceptance does not add technical evidence for the previously recorded runtime, listening or hardware limitations.

## Later decisions

Decisions taken during feedback. Where they differ from the text above, they win.

- Instruments belong to tracks, not parts: track selection is independent of part selection, an empty track can take an instrument, and moving a part leaves the instrument on its track.

## Evidence

[History and evidence](../Evidence/D08-Hybrid-Instruments.md).
