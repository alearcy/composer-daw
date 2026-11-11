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

## Implementation — 2026-10-24

- Keep native Tracktion AudioTracks and version-2 project files; accept mixed MIDI/WaveAudioClip content. Validate raw audio ranges before engine construction; preserve missing audio references and plugin state. No audio import/editing UI.
- Enable JUCE VST3 and macOS AU host formats consistently for all CMake targets. Reuse Tracktion PluginManager/KnownPluginList and JUCE PluginListComponent, including its scan blacklist and separate-process scanner. The app recognizes scanner child launches without opening the main editor. No dependency checkout was edited.
- Instrument menu targets the selected track: discover, load/replace, native editor with generic fallback, remove. Asynchronous loads wait up to 30 seconds; previous instrument and route remain until successful creation. New/open/import/history cancel pending replacement. Tracktion owns the chain, output, history and opaque state. Missing instruments remain replaceable and show recovery guidance after opening.
- Track MIDI targets the selected track. Hosted tracks use default audio output. Play no longer rewrites routes; existing native MIDI route IDs remain authoritative, including older D04 files. Stop releases all routed external destinations and requests hosted panic through Tracktion's audio callback. Graph changes are dispatched before Play and stopped history/replacement operations.
- Save flushes plugin state. Discard checks synchronously compare flushed plugin state before deciding whether to prompt, covering Tracktion's delayed dirty notification. The status timer updates title/history/transport without cancelling editing gestures.

## Validation

Automatic, native lifecycle, GUI, listening and physical timing are separate evidence.

- Debug macOS arm64 build with the matched local Tracktion 3.5.0 / JUCE 9.0.5 pair. Configure and build commands are in README.
- CTest: **4/4 passed**, final complete run 3.52 seconds. `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure`. Tests include mixed MIDI/audio source and placement persistence, invalid audio rejection before construction, missing-plugin identity/opaque state, failed replacement, remove/undo/redo, two independent hosted instrument states, immediate unsaved plugin parameter protection and state roundtrip.
- Native optional checks: `rtk proxy build-tracktion-matched/TransportTests_artefacts/Debug/TransportTests --hosted` and `rtk proxy build-tracktion-matched/ProjectSessionTests_artefacts/Debug/ProjectSessionTests --native-instruments`, outside the sandbox with native device access. Both final native runs passed. The former verifies two silent hosted tracks plus a third virtual external MIDI destination, unchanged routes, held note/sustain release on all 16 channels and immediate remove/undo. Its injected instruments deliberately do not clear notes during prepare/reset. The latter loaded installed Apple DLS AU and Zebra2 VST3, advanced playback, saved/reopened state, created editors and undid removal. Neither establishes listening acceptance.
- DSP validation: targeted dsp-engineer source review identified that clearing the graph before a hosted panic can discard the request. Ordinary Stop now retains the stopped graph and requests native panic after initialization. The agent hit its usage limit before final diff review; no completed independent sign-off is claimed. The native regression checks the actual callback path. No callback allocation, locking or processor calls were added by the app.
- Test development: native device startup and deferred plugin/history changes need to settle before the held-note probe. Early probes stopped around quarter 0.85 and failed to establish a held note; the settled probe passes. The immediate-start behavior remains an unresolved reliability case for D08/D10, not a timing guarantee. Raw invalid audio initially triggered an engine construction assertion; preconstruction validation now rejects it atomically.
- Diagnostics: Debug output includes assertions in existing failed-save/history paths. The installed Zebra2 lifecycle run also reported JUCE VST3HostContextHeadless/AsyncUpdater leak-detector warnings at process exit; successful exit alone does not establish clean plugin unloading. These dependency/runtime diagnostics remain open.
- GUI: launched the rebuilt app, observed the per-track Instrument/Track MIDI controls, opened the instrument menu and native discovery list/options. Blank startup remains clean. No end-to-end scan/load/editor parameter gesture or exhaustive accessibility acceptance is claimed.
- Visual scope: extend the established ivory/green/rust JUCE surface; no new design system. Native list/header and menu colours use existing tokens. Existing DESIGN.md still describes D02 geometry; Impeccable's platform catalog misclassifies macOS as web and reports unrelated config drift. No HTML/mobile conversion or unrelated metadata repair was made.
- Graphify: used existing graph for ownership discovery. Its health report flags one self-loop and collapsed relationships (32 directed endpoint groups); it is a location aid and was not rebuilt.
- Listening, physical output/channel routing, real timing/PDC, unplug recovery, full VoiceOver, minimum-window interaction, AUv3 asynchronous loading, Release and Windows remain unverified. No D09 work started.

## Manual acceptance

1. Select a track using Traccia or its timeline row, including an empty track. Use Instrument > Discover plugins... to scan installed VST3 and Audio Unit formats. Load a VST3 instrument, open its editor, choose a sound, and play/edit a passage. Confirm sound through the device and channels selected in Audio settings. Repeat with an AU instrument.
2. Save, change a plugin parameter, immediately choose New/Open/Quit and confirm the unsaved-change prompt. Cancel, save, then reopen; confirm sound and state. Replace and remove the instrument; verify undo/redo.
3. Use two different instruments on separate tracks and Track MIDI on a third track. Play all three; confirm independent routes and sound. Stop, seek, change the MIDI destination, remove/undo an instrument and replace the project while notes and sustain are held; confirm no stuck notes or unexpected sound. Include immediate Play after loading/replacing/undo, without waiting.
4. Open a copy while its plugin is unavailable: confirm the recovery message, save/reopen without losing state, then reinstall/reopen or explicitly replace it. Test failed replacement while a working instrument is loaded.
5. Confirm mixed MIDI/audio persistence with existing fixtures; audio import/editing stays deferred. Check keyboard access, native plugin-window close/resize and the minimum app window separately.

On 2026-10-25 the user stated “D08 completed, work on next task”; D08 was moved to DONE on that basis. This acceptance does not add technical evidence for the previously recorded runtime, listening or hardware limitations.

## Track ownership correction — 2026-10-25

The user reported that hosting works and requested instruments be associated with tracks rather than parts. Instruments were already stored in Tracktion's track plugin chain; the UI incorrectly derived the target exclusively from the piano-roll part. Track selection is now independent of part selection. Traccia and timeline rows select the instrument/MIDI target; adding a track selects it immediately, even without a part. Selecting a part selects its track. Multiple parts on one track share its instrument, and moving a part leaves the instrument on the original track. Selection remains navigation state, outside musical undo and project serialization; native plugin state and routes retain their existing persistence.

Regression checks cover assigning an instrument to an empty track without creating/selecting a part, independent instruments, shared ownership across parts, moving a part without its instrument, invalid selection and save/reopen. No audio callback, playback scheduling or plugin-loading mechanism changed. The user's general success report does not identify which prior listening/physical/timing scenarios were exercised; earlier limitations remain recorded above.

Validation for this correction: Debug arm64 build passed; CTest passed 4/4 in 3.53 seconds, including the new track-ownership checks. Native GUI verification was attempted but the computer-use service failed to start its pipe; this revision's track-row/selector gestures are not visually verified. Listening and hardware checks were not repeated because the change only affects message-thread selection and targets.
