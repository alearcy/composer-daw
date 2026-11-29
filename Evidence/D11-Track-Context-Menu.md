# D11 — Track context menu: rename and delete · evidence

[Specification](../Specs/D11-Track-Context-Menu.md)

## Validation

Add focused model/history regression coverage for rename, deletion and restoration. Manually verify right-click targeting, rename confirm/cancel, active/final-track deletion, undo/redo and save/reopen. Record automated checks, GUI gestures, listening and hardware separately.

## Implementation — 2026-10-25

- Header right-click and the tabbable **Track...** button expose Rename Track and Delete Track. Menu/dialog callbacks retain track identity and guard component lifetime; selection changes cannot retarget an action.
- Rename starts from Tracktion's displayed name, trims input, rejects blank names, and uses native undo history. Cancel does not mutate the model.
- Deletion stops playback, flushes plugin state, closes its editor, cancels a pending load for that track, and uses `Edit::deleteTrack` for contents/routing cleanup.
- Updated by the composer: deleting the final track leaves zero tracks and zero parts. No replacement track or part is created. The MIDI editor closes whenever no selected MIDI part exists; Undo restores deleted content.

## Validation — 2026-10-25

- Automated: `rtk proxy cmake --build build-tracktion-matched -j 4` passed. `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4 (MidiEditing, ProjectSession, Transport, TracktionFeasibility). Focused regressions cover rename/blank rejection/history, nonselected/stale targets, active/final deletion, selection recovery, MIDI notes, hybrid audio, stored routing, opaque missing-plugin state, live hosted parameter restoration, and save/reopen.
- GUI: launched native app; right-clicked Piano while Traccia 2 remained selected, renamed Piano to Strings D11 and observed updated part labels; cancelled a second rename without changing Traccia 2; deleted the part-bearing and final track; undo restored Traccia 2, redo restored the fresh track; saved `/private/tmp/Composer-D11-GUI.composer`, created a new project and reopened the saved result successfully. Tab navigation reached Track..., Return opened the menu, and Down/Return opened Rename. This exposed an empty generated-name prefill, corrected through Tracktion's displayed-name accessor. Relaunched the final build, deleted the final track, and confirmed Rename prefilled `Track 1`; cancelled and restored Piano with Undo.
- Listening: not performed. Hardware: not exercised. Physical routing and exhaustive VoiceOver are not established by these checks.

## Closure — 2026-10-25

User acceptance: “it works, close D11.” D11 is closed, including the confirmation popup, final-track empty state and final-part deletion revisions. Earlier pending manual-check notes above describe the validation state at those implementation stages; user acceptance supersedes the pending acceptance status. Automated evidence remains the recorded successful build and 4/4 CTest result. Listening, hardware and exhaustive VoiceOver were not separately verified. No next task started.
