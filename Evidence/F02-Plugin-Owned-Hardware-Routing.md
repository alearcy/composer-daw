# F02 — Plugin-owned hardware routing · evidence

[Specification](../Specs/F02-Plugin-Owned-Hardware-Routing.md)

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
