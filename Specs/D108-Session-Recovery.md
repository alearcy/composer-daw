# D108 — Session recovery

Status: closed at the composer's request on 2026-11-23. The specification and startup proposal were approved on 2026-11-23. The composer chose a checkpoint about once a minute, an explicit choice at launch, and recovery of audio takes interrupted by a crash.

Extends [D03](D03-Arrangement.md) and [D05](D05-Audio-Editing.md) project packages, [D97](D97-Startup-Session.md) and [D98](D98-Startup-Chooser.md) launch, [D106](D106-Audio-Recording.md) and [D76](D76-Audio-Takes.md) recording, and [D88](D88-Plugin-Sandboxing.md) plugin quarantine.

## Behaviour

- Keep the latest complete recovery copy for a changed document, including an untitled one. Aim for a checkpoint about once a minute during ordinary editing or playback. Take a checkpoint once recording has been committed at Stop. If an edit or background operation temporarily makes a snapshot unsafe, retry once it is safe. A failed checkpoint keeps the last usable copy and reports the failure without repeatedly interrupting the composer.
- Preserve committed arrangement, MIDI, audio edits, automation, routing, serializable plugin state and the project-owned media needed by the copy, including finalized recordings and frozen audio. Use the existing document format and validation. Keep recovery files in persistent local application data. Avoid recopying unchanged media each minute and keep referenced media available across ordinary project cleanup. External media retains its existing references.
- A checkpoint neither changes the saved project nor changes its dirty state, undo history, transport, selection, recent sessions or active monitoring. A successful Save or an explicit discard on a normal session exit retires the superseded copy. Cancelled or failed operations keep it.
- During audio capture, retain a recoverable starting state and the track, channel, sample-rate and placement information needed to reopen each input. The recording writer checkpoints the recoverable extent about once a minute and preserves complete sample frames it can validate. Recover multitrack audio with the original alignment and punch limits. A loop recording preserves the recoverable passes and identifies a partial final pass. Reuse the existing take and overlap rules where the interrupted capture supplies enough information. Never fill absent frames with silence or present a partial take as complete. Report an input that cannot be recovered while retaining usable inputs and project edits. In-flight MIDI events and frames still in memory at process death are outside this task.
- On launch, offer usable recovery copies before the normal startup action. Honor the existing startup crash guard and quarantine on recovery loads. Open a recovery as a separate, unsaved document and use Save As to keep it. Leave the recovery available until a successful save or explicit discard. A failed or interrupted recovery open leaves the copy available and returns control to the composer on the next launch.

## UI proposal

Reuse the [Startup view](../UI/Library/views/startup.md), its panel, list rows and buttons. When copies exist, show `Session recovery` with the selected project's name (`Untitled session` when applicable), original location if known, and local checkpoint time. The details identify interrupted audio and any missing inputs when known. The primary action is `Open recovery copy`. `Continue` follows the configured startup mode and keeps the copy available. `Discard recovery copy…` asks for confirmation and removes only the selected recovery. After a successful recovery open, show a status message that the copy needs Save As and identify any partial audio takes. Reuse the loading screen while opening. Register the new user actions in the shared command registry with context availability, Commands search, Actions and assignable shortcuts.

## Implementation constraints

Separate snapshot creation from the normal save path, which stops transport and ends take and automation gestures. Reuse the editable project representation and package media rules. Collect live model and plugin state on their owning thread. Perform recovery file I/O away from the audio callback. Publish a new checkpoint only after its state and referenced media can be reopened. Keep the recording queue and overflow reporting from D106. Record the supported failure model for interrupted writes, process death and disk errors in the verification evidence.

## Acceptance

1. After a forced process exit, reopen both a previously saved project and an untitled project from recovery. Verify unsaved MIDI, routing, automation, hosted plugin state and audio media. Compare the original saved project before and after recovery and Save As.
2. Kill a recording process after a checkpoint and recover playable input audio. Verify channel count, sample rate, duration and alignment, including punch or loop capture and a partial final pass. Verify that normal Stop commits once and that recovery reopens the finalized take without duplication.
3. Exercise checkpoint interruption, storage failure, interrupted recovery open and a missing source. Verify the previous good checkpoint remains available when applicable and usable inputs survive a partial failure.
4. Verify normal save, discard, cancel and Continue behavior. While checkpointing, verify transport and monitoring continue and the project retains its dirty and undo state.
5. Run the relevant build and automated gates. Compare a real-component startup snapshot with the approved proposal and exercise the launch choices in the app. Record physical recording and listening evidence separately.

## Evidence

[History and evidence](../Evidence/D108-Session-Recovery.md).
