# D11 — Track context menu: rename and delete

Status: DONE. User accepted 2026-10-25. Depends on D03/D08. Requested 2026-10-25.

## Scope and acceptance

Right-clicking a track header opens a menu with Rename Track and Delete Track, targeting the clicked track even when another track is selected. Use the existing JUCE interface and Tracktion model/history.

> **Rename was superseded by [D20](D20-Inline-Track-Renaming.md) on 2026-10-26.** The menu opens the
> shared inline editor there, never the dialog described below; the rename requirements are kept only
> as this task's history. Delete, its confirmation and the empty-project rules remain current, and the
> track menu is the surface that later backlog work extends (D50 pin, D54 track views).

- Rename presents the current name for editing. Confirm applies it everywhere the track name appears; cancel leaves it unchanged. Reject blank names.
- Delete removes the track and its contents, routes and hosted instrument through the owning model. Selection and the piano roll recover safely, including when deleting the active or final track; do not leave stale references.
- Rename and deletion are undoable/redoable. Undo restores deleted content, routing and instrument state. Save/reopen preserves the resulting project.
- Keep these actions available through a keyboard-accessible menu as well as right-click.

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

## Populated-track deletion confirmation — 2026-10-25

Deleting a track containing MIDI or audio parts now opens a confirmation popup naming the track. Cancel (the default action) leaves track, parts, selection and history unchanged. Delete track removes the captured track and all its parts through the existing undoable model operation. Empty tracks delete immediately. Both header and keyboard-accessible menus share this confirmation path.

Validation:

- Automated: `rtk proxy cmake --build build-tracktion-matched -j 4` passed; `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4. Focused coverage distinguishes populated, empty and stale tracks.
- GUI: confirmation Cancel/Delete gestures remain unverified. CUA app binding repeatedly failed with `Computer Use server error -10005: timeoutReached`, using bundle ID, full app path and display name. Inventory still reported Composer DAW running; no app process was forcibly terminated.
- Manual acceptance still needed: delete a track with a part, cancel and verify both remain; repeat and confirm deletion, verify track and original part disappear, then Undo restores both. An empty track should delete without a popup. The former last-part replacement behavior is superseded by the empty-project requirement below.
- Listening/hardware: not exercised; this change adds a UI confirmation and does not change the deletion model.


## Empty sequencer after final-track deletion — 2026-10-25

- Confirmed final-track deletion leaves zero tracks/parts and invalid track/part selections. The arrangement fills the editor area and shows **No tracks yet** with guidance to add a track or import MIDI. Piano roll, note inspector and MIDI editing controls are hidden; track/instrument/routing actions are disabled where no track exists.
- Empty projects save/reopen normally. Add Track remains available; adding a MIDI part reopens the editor. Undo/Redo restore/remove the deleted track with its content and plugin state.
- Model reads tolerate absent selections; note edits, part seeking, routing and instrument loading reject invalid empty-project actions. File validation still checks existing MIDI/audio content.
- Tracktion scene state is initialized before clearing new/open/import history: restoring the final track must not create that internal tree recursively during Undo.
- Automated: `rtk proxy cmake --build build-tracktion-matched -j 4` passed; `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4. Regressions cover zero-track save/reopen, empty-track and populated-track Undo/Redo, safe no-selection reads, rejection of stale editing/routing, creating a track/part after emptiness, plus existing audio/routing/plugin restoration.
- GUI: the running app contains unsaved changes and was left intact. Restart into the rebuilt app, cancel then confirm final-track deletion, verify the empty state and hidden MIDI editor, Undo/Redo, then add a track and MIDI part to reopen the editor. These gestures remain pending.
- Listening/hardware: not exercised; no DSP or scheduling changes.

## Final-part deletion — 2026-10-25

The composer confirmed the final-track empty-state behavior works, then requested the same ability for the final MIDI part. **Elimina parte** is now enabled whenever a part is selected. Deleting the last part leaves its track intact and closes the MIDI editor through the existing no-part state. Undo restores the part and its notes; Redo deletes it again. Save/reopen retains tracks without parts, and **+ Parte** can reopen the editor with a new part.

Validation: `rtk proxy cmake --build build-tracktion-matched -j 4` passed; `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4. Focused regressions verify final-part deletion, stale-target rejection, retained track, note restoration through Undo/Redo, partless save/reopen, and creation of a new part. User confirmed the final-part behavior works and requested D11 closure on 2026-10-25. Listening/hardware were not exercised.

## Closure — 2026-10-25

User acceptance: “it works, close D11.” D11 is closed, including the confirmation popup, final-track empty state and final-part deletion revisions. Earlier pending manual-check notes above describe the validation state at those implementation stages; user acceptance supersedes the pending acceptance status. Automated evidence remains the recorded successful build and 4/4 CTest result. Listening, hardware and exhaustive VoiceOver were not separately verified. No next task started.


## Shift selection and batch deletion — 2026-10-25

- Click a track header to select it; Shift-click another header to select the inclusive range from the original anchor. All selected headers are highlighted. Plain track/part selection and creating/opening a project reset the range; routing/instrument controls continue to use the active endpoint.
- Right-click inside the range or open **Track...** to use **Delete Selected Tracks**. Right-click outside the range still targets only the clicked track, preserving D11 targeting. Rename is disabled for a group.
- Delete/Backspace with the track-header timeline focused deletes the selected tracks. Piano-roll note deletion and text editing retain their own focus behavior.
- Both deletion paths capture stable identities. If any selected track has MIDI or audio parts, one popup names all targets; Cancel is the default and preserves them. Empty groups delete immediately. Repeated Delete cannot replace an outstanding confirmation.
- The shared batch operation validates every identity before mutation, deduplicates targets, retains plugin-state/editor/pending-load cleanup, and deletes through Tracktion in one transaction. One Undo restores the group, its order and content; Redo removes it again. Selection safely recovers after deleting all tracks.

Validation:

- Build: `rtk proxy cmake --build build-tracktion-matched --target ComposerDAWApp ProjectSessionTests -j 4` passed.
- Automated: `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4. Added forward/backward/shrinking ranges, invalid selection, atomic stale-target rejection, duplicate/empty targets, one-step batch Undo/Redo with notes/order, save/reopen, Shift-header gestures and immediate empty-track Backspace deletion. Existing single-track content/routing/plugin checks exercise the shared deletion path.
- Native GUI (CUA): selected Piano and Traccia 2 with Shift, inspected both highlighted headers, pressed macOS Delete/Backspace and saw a popup naming both even though only Piano contained a part. Cancel preserved both tracks and the part. The Track... menu showed the same group confirmation; confirming removed both and closed the MIDI editor. One Undo restored both and the original part. Right-clicking a selected header also opened the group deletion confirmation; cancelled successfully.
- Test limitation: a draft dialog test crashed in JUCE's display lookup when creating an alert from the headless terminal process. Popup checks are recorded above as native GUI evidence; the automated suite covers the model, gestures and empty deletion without opening a dialog. No exhaustive VoiceOver, listening or hardware checks; no DSP/scheduling changes. Composer acceptance of this follow-up remains separate.
