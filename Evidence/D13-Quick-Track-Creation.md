# D13 — Quick track creation · evidence

[Specification](../Specs/D13-Quick-Track-Creation.md)

## Validation

Verify shared creation/history behavior automatically. Manually check both gestures, existing-row double-clicks, an empty project, a scrolling track list, keyboard activation, undo/redo and save/reopen. Record automated checks and GUI gestures separately; listening/hardware are not evidence for this interaction task. 

## Implementation and evidence — 2026-10-25

- `Arrangement::Timeline` adds a native + button below the final header, named **Add Track** for accessibility. Its horizontal position follows the fixed column; vertical position and scroll extent follow track count. The existing toolbar action remains available.
- Left double-clicks in empty track-column space call the same `ProjectSession::addTrack()` operation as the button. Existing headers, ruler, canvas and child controls do not invoke the empty-space handler. Tracktion continues to own defaults, history and persistence.
- Build: `rtk proxy cmake --build build-tracktion-matched --target ComposerDAWApp ProjectSessionTests -j 4` — passed.
- Automated: `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` — 4/4 passed. Added shared-creation, default name/selection, unchanged existing parts, click targeting, native Return activation, undo/redo, save/reopen order, empty-project and both-axis scrolling/deletion layout checks in `ProjectSessionTests`.
- Native GUI (CUA): + and empty-column double-click each created one track; existing-header double-click selected without adding. Tab navigation reached Add Track; Return added one track. Scrolling an eleven-track list exposed + below its last row. Deleting the sole populated fixture track left + available; both gestures recreated a first track. Undo removed creation; redo restored it. Saved `/private/tmp/D13-GUI.composer`, created a separate fixture, and reopened the saved project; adding the next track produced `Traccia 12`. The original MIDI part remained available.
- Visual: inspected normal, scrolled and empty native layouts; restored the existing plain empty-state background after inspection.
- Limits: no exhaustive VoiceOver check or composer acceptance claimed. Listening/hardware not applicable. Graphify navigation used the existing graph; its health report flags collapsed parallel edges and one self-loop, so source/tests supplied behavioral evidence.
