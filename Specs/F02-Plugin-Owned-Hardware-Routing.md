# F02 — Plugin-owned hardware routing

## Scope

Hardware instruments use the already-installed VirtualExternal instrument in FX slot 1, like any hosted VI. The plugin owns MIDI output and audio-return selection. Do not add an External Instrument configuration, DAW audio-input selector, plugin-specific state translation, or additional FX slots.

Track MIDI input, record enable, manual MIDI monitoring and audio output remain. Monitoring controls keyboard MIDI forwarding, not plugin audio-return gain. No audio graph, DSP, latency/PDC or plugin code was changed.

## Implementation

- Removed direct external-MIDI selection from track overflow, Actions/keyboard configuration and Commands search. Reserved its stable command ID so later IDs and saved shortcuts do not shift.
- Removed the destination popup. Legacy model APIs remain compatibility-only, with their safety checks and tests; new hardware routing is through FX 1.
- On reopening legacy projects, report track names and stored routes with VirtualExternal migration guidance. FX tooltip/menu repeats the guidance; audio-output selection explicitly warns that it replaces the old route.
- Preserve legacy routes on save/reopen and missing-device polling. A disconnected destination stops playback without silently rewriting the project or dirtying it.
- Existing successful plugin loading replaces the legacy route with default audio in the same Tracktion undo transaction. Failed loading leaves the route intact. Undo restores the old route and instrument state; redo reapplies migration. Explicit audio-output selection is another undoable replacement.
- VirtualExternal configuration remains entirely in its editor and persisted opaque plugin state. No automatic instantiation or guessed port/channel/input mapping. Legacy routes can still play when their devices are available until the user migrates.

## Validation

- Build: `cmake --build build-tracktion-matched -j 4` passed with the local Tracktion/JUCE pairing.
- Automated: `ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4. Regressions cover retired command availability, legacy save/reopen, failed/successful plugin migration, undo/redo and existing hosted state/audio-route preservation.
- Native automated hosting: `build-tracktion-matched/TransportTests_artefacts/Debug/TransportTests --hosted` passed, including repeated unavailable-device checks preserving the legacy route and clean document state. Uses injected instruments and software MIDI ports; not VirtualExternal hardware/listening evidence.
- GUI launch: `open` accepted the app bundle; a Composer DAW process was present. An existing process was not terminated, so this does not prove a fresh rebuilt process or GUI gesture acceptance.
- User acceptance: user confirmed “ok it works” after trying the change. F02 accepted; individual GUI gestures, hardware configuration, Live-on/off cases, persistence/migration steps and physical latency were not separately reported or measured.

## Manual acceptance

1. Relaunch the rebuilt app after saving any open work. Confirm no external-MIDI destination action in track overflow, Commands or Keyboard.
2. Load VirtualExternal in FX 1; open its editor and select hardware MIDI port/channel and audio-return device/input. Choose the track audio output.
3. With Live off, play a MIDI part and hear the hardware return. With Live on and a keyboard input selected, play the keyboard. Confirm no doubled monitoring.
4. Save/reopen and verify plugin routing is restored. Test a legacy project: retain its route before migration, load VirtualExternal explicitly, then Undo/Redo. Configure the plugin manually; migration does not copy hardware settings.
