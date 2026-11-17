# D106 — Audio recording to disk

## Status

DONE 2026-11-15 — user acceptance after app testing with an Audient EVO16 ("Ok chiudi"), including the 2026-11-15
acceptance fixes. Spec approved by the user 2026-11-14 ("Approve, do mockup"). Mockup (Claude Design) approved by the user
2026-11-14 ("Approve all"):
https://claude.ai/artifact/Fog4bUWpYRKwRA6v371uyw — boards 1 (recording), 2 (after Stop, muted covered piece),
3 (disk stop notice, refusals, track menu). Extends [D24](D24-Audio-Input.md) (audio input
and explicit monitoring), [D100](D100-MIDI-And-Audio-Tracks.md) (audio tracks), [D19](D19-Track-Controls.md)
(arm), [D15](D15-MIDI-Recording.md) (recording workflow), [D90](D90-Locators.md) (punch) and
[D05](D05-Audio-Editing.md) (package media, audio parts). Audio takes and comping stay in D76.

## Interview — 2026-11-14

- Several audio tracks can be armed and record together. MIDI keeps one recording track.
- One Record pass can record the armed MIDI track and the armed audio tracks together.
- Recording over an existing audio part creates a new part on top; nothing is deleted. In the covered
  stretch only the new part plays: the old part is split at the edges and the covered piece is muted.
- Files are WAV 24-bit.
- Audio monitoring stays explicit (D24); recording never turns it on.
- If disk writing cannot keep up, or the disk fails or fills: stop, keep everything recorded up to there,
  and say so.
- The arrangement shows a live waveform while recording.
- Punch and count-in apply as for MIDI. With loop on, one long pass is recorded; separate passes are takes
  (D76).
- Real-time path: patch Tracktion's recording queue build-locally (the D21/D24 technique), keeping Tracktion's
  recording model.

## Behaviour

### Arm

- The track arm button and the existing arm command now work on audio tracks. Audio arms are independent:
  arming an audio track never disarms another track. MIDI arm stays exclusive among MIDI tracks, as in D19.
  The chord-lane arm is unchanged.
- Arming is saved in the track state and undoable, as for MIDI. Arm changes are refused during a take.

### Record

- **Record** records, in one pass: the armed MIDI track (D15/D19 rules, including the selected-track fallback
  when nothing at all is armed) and every armed audio track.
- Before starting, every armed audio track must have an available audio input (D24). Otherwise Record is
  refused and the message names the first track and its problem ("Strings Hi: choose an audio input" /
  "Strings Hi: input 3–4 unavailable"). Nothing starts partially.
- Count-in (D90 settings) and punch apply to audio as to MIDI: the part keeps only what lies between punch in and
  punch out; the lead-in plays. (Implementation, 2026-11-14: as for a MIDI take, Stop crops the part to the punch
  range; the file holds the whole pass, which a later trim can reveal.)
- **Loop on:** one long pass is recorded. The resulting part covers the loop range and plays the last complete
  pass. (Implementation, 2026-11-14: Tracktion cuts the passes into files of their own, `<name>.wav`,
  `<name>_take_2.wav`, …; the part plays the last complete one and the others stay in `Audio/` for D76. Tracktion's
  own take list is not used: choosing one of its file takes deletes it.)
- Recording does not change audio monitoring. Monitoring follows the D24 switch of each track.
- Tracktion's input-latency compensation places the part where the performance was heard; the part starts
  at the punch in or at the record start position.

### Files

- One mono or stereo WAV 24-bit file per recorded audio track, at the project sample rate, with the channel
  count of the track's selected input. The file goes into the package's `Audio/` folder (untitled projects:
  the session folder, per D05). Name: `<track name> <n>.wav` with the first free `n`.
- Undoing a recording removes its parts. The file stays in `Audio/`; cleaning unused media is out of scope
  (D05).

### Stop and overlap

- Stop commits all audio and MIDI results in one undo transaction "Record".
- For every existing audio part on a recorded track that overlaps the new part, the old part is split at the
  new part's edges and the covered piece is muted. The covered pieces stay in place, are shown as muted under
  the new part, and can be unmuted. Parts outside the range are untouched.
- Saving, closing the project, quitting, changing the audio device, its sample rate or buffer size, or an
  input device disappearing first stops and commits the take, as D15 does for MIDI.

### Live view

- While recording, each recording audio track shows the rust recording region growing from the start, with
  the live waveform of the incoming signal. Stop replaces it with the committed part and its normal waveform.
  With punch on, the region is drawn only between punch in and punch out, as the part Stop keeps; the lead-in
  and the stretch past punch out are not drawn. The waveform is anchored to the file time of each pixel, so it
  never shifts while the file grows.
- A mono input is heard and metered on both sides of its track (mixer and channel strip meters equal); the
  recorded file stays mono.
- An arm toggle never touches the audio device. Automatic low latency (D38) holds from Record to Stop: Record
  applies the low buffer before the take (and its count-in) starts, Stop restores the normal one. Reopening the
  device stalls the UI for about a second on Core Audio, so it happens at those two moments only.
- Enabling audio input monitoring needs no confirmation; the command's description names the feedback risk.

### Overflow and disk errors

- Capture and disk writing are separate. The audio callback only copies input into blocks from a pool
  allocated before the take starts; a writer thread writes them to disk.
- If the pool runs out (the disk cannot keep up), the callback drops nothing silently: it raises an overflow
  flag and stops queueing. The file keeps every sample up to the last block queued, with no gap inside it.
  The message thread then stops the transport, commits what was recorded, and shows: "Recording stopped at
  bar 34: the disk could not keep up. Audio up to there was kept."
- A disk write failure, or free space below the Tracktion threshold, follows the same stop-and-keep path with
  its own message ("…the disk is full." / "…writing to the disk failed."). It replaces Tracktion's generic
  warning.
- The same flag is raised when the callback cannot take the writer lock without waiting (only possible while
  Stop is closing the file).

## Real-time design

Tracktion's stock path is called from the audio device callback (`WaveInputDeviceInstance::acceptInputBuffer`
→ `WaveRecordingContext::addBlockToRecord` → `WaveInputRecordingThread::addBlockToRecord`). It takes
`fileWriterLock`, two `CriticalSection`s, may allocate a new `QueuedBlock` when the free list is empty and
resizes block buffers. It never reports an overflow: the queue grows and a log line is written past 500
pending blocks.

The generated Tracktion translation unit (`cmake/TracktionMidiSafety.cmake` mechanism; the dependency
checkout is never modified) replaces that path with:

- a pool of fixed-size blocks preallocated on the message thread when the take starts, sized for a fixed
  number of seconds of the armed inputs at the current rate and buffer size; block buffers never resize in
  the callback (a callback larger than one block uses several);
- lock-free single-producer handoff from the callback to the writer thread, and back to the free list;
- `try_lock` on the writer lock; failure or an empty pool raises the per-take overflow flag and stops
  queueing for that take;
- write failure and low disk space reported through the same flag instead of Tracktion's warning.

Each replacement is anchored and fails the build if the Tracktion source no longer matches, as D21 does.
Clip creation, punch, loop, latency compensation and recording thumbnails stay Tracktion's. The change touches
real-time code, persistence and concurrency, so it needs a high-reasoning review before closure.

## UI

To design in Claude Design and approve before implementation: armed and recording states on audio track
headers (several at once), the live waveform recording region, muted covered pieces under a new part, and
the stop message for overflow and disk errors. The library files in `UI/Library/` are updated with the code.

Arm and Record are existing registry commands; their availability now includes audio tracks. One new action,
**Mute Part** (a toggle on the selected parts, Tracktion clip mute, undoable, saved), is needed to unmute a
covered piece: it goes in the shared registry, the part context menu with its live binding, Commands search,
and takes an assignable keystroke (unassigned by default). A muted part plays nothing and is drawn muted.

## Acceptance

Automated, with the hosted software audio device and injected signals:

- Two audio tracks (mono input, stereo pair) and one MIDI track record in the same pass; each file matches the
  injected samples exactly after the reported latency offset; channel isolation holds; parts land at the
  expected positions; MIDI is unchanged by the audio take.
- Punch: audio only inside the range. Count-in: the part starts at the record position. Loop: one file, the
  part plays the last pass.
- Overlap: old parts split at the edges, covered pieces muted, outside pieces untouched; one undo removes the
  take and restores the old parts; redo; save and reopen.
- Refusals: armed audio track without input or with an unavailable input; arm change during a take.
- Overflow forced by stalling the writer thread: transport stops, the file ends at the last queued block with
  no gap, the message names the bar. Write failure and low disk take the same path.
- No allocation and no blocking lock in the audio callback during a take (allocation hook in the test
  callback).
- Device rate change and input removal during a take stop and keep the recording.

Native: GUI launch with arm/record/stop on several audio tracks, live waveform, overflow message. Listening
and a physical interface: recorded content, placement against the click, no dropouts at 64/128 samples.
Each kind of evidence is reported separately.

## Implementation — 2026-11-14

- `Source/AudioRecordQueue.h`: the capture/writing split. A pool of blocks sized at each take's start for 6 s of the
  armed inputs, in blocks of the device's buffer size (about 2.3 MB per input at 48 kHz, whatever the buffer); two
  lock-free single-producer/single-consumer index FIFOs between the device thread and a writer thread; one stop
  reason per take (overflow, disk full, write failed), first cause wins, nothing queued after it.
- `cmake/TracktionMidiSafety.cmake` (D106 block): the generated `ComposerWaveInputDevice.cpp` hands Tracktion's
  recorded blocks to the queue, takes the file-writer lock with `try_lock`, queues the start silence without
  Tracktion's scratch buffer, preallocates the input buffer (2 × 8192), takes the context lock with
  `try_lock_shared` (a miss once a context is writing raises overflow) and turns the low-disk check into the stop
  reason. Every replacement is anchored. Clip creation, latency compensation and thumbnails stay Tracktion's.
- `Source/ProjectSessionRecording.cpp`: targets check, take preparation (WAV 24-bit, overlay merge mode, the
  package `Audio/` folder through `EngineBehaviour::getFileForNewAudioRecording`, names `<track> <n>.wav` with `/`
  `\` `:` turned into `-`), Stop placement (package reference, name, punch crop, loop pass, split and mute of
  covered pieces, D70 crossfades reconciled), the live preview from Tracktion's recording thumbnail, the stop notice
  and Mute Part. A device change stops the take only when the device, rate, buffer or active inputs differ from the
  take's start (Tracktion also broadcasts a change when a recording format is set).
- Arm: `composerRecordArm` as before; `armedTrackIdentity()` is now the armed MIDI track, `armedAudioTracks()` the
  audio ones. Record's command and button read "Record"; a MIDI-only take keeps its undo name "Record MIDI", any take
  with audio is "Record".
- Muted parts are ignored by D70's overlap and crossfade logic. Kit: `Icon::muted`, `Icon::layers`, and a NoticeBox
  with an empty secondary hides that button.
- Residual, pre-existing in Tracktion and not changed: the device callback takes `WaveInputDevice::instanceLock` and
  the instance's `consumerLock`, contended only while playback instances or the live-input graph are rebuilt, which
  a take does not do.

## Acceptance feedback — 2026-11-15

The composer's first app test reported four issues, fixed as localized changes:

1. Mono input metered on the left only: Tracktion builds the live-input node with the device's channel set; a
   mono device now feeds a stereo node (`cmake/TracktionMidiSafety.cmake`, `createLiveInputNodeForDevice`), whose
   process copies the last channel into the extra ones. Recording reads the device, not this node.
2. Arm took about a second to light: automatic low latency was on, so each arm reopened the device inside the
   click (the arm itself measured 0.1 ms). A first fix deferred the change by 40 ms; the button lit at once but
   the meters still froze. The composer chose to move automatic low latency to the take: `setTakeLowLatency()`
   from Record (before the take's buffers are sized) to Stop; arming never reopens the device. A failure
   reaches the status row (`onLowLatencyFailed`).
3. With punch on the live region grew from the record start: it is now clamped to the punch range.
4. Waveform artifacts while recording: the drawn file offset was recomputed every frame from the written length,
   which grows a disk block at a time, so the whole waveform jittered. Columns now read fixed file stretches from
   the part's start (`AudioRecordingPreview::fileStart`, from the transport; a loop pass is identified from the
   written length and the loop geometry), and unwritten columns stay empty.
5. The monitoring confirmation appeared on every enable: removed at the composer's request (D24 changed); the
   feedback warning stays in the command's description.

## Evidence — 2026-11-14

Debug macOS arm64, Tracktion 3.5.0 / JUCE 9.0.5 (`.dependencies/tracktion_engine`):

- `cmake --build build-tracktion-matched -j 8`, then `ctest --test-dir build-tracktion-matched -j 4`: **36/36 passed**,
  including the new `AudioRecording` test (`TransportTests --audio-recording`, `Tests/AudioRecordingChecks.h`, hosted
  software device, 4 in / 4 out, 48 kHz / 128). It covers: independent audio arms beside the exclusive MIDI arm, with
  undo; refusal of an armed track without input; arm refused during a take; two tracks in one pass (mono and stereo
  inputs), both with live previews; WAV 24-bit files in `Audio/` named after their tracks and referenced as imports;
  each file sample-exact against the injected ramp with no gap, and left/right kept apart; the part placed at the take
  start; undo/redo of a take, with its files kept; a second take over part of the first (split in three, the covered
  piece muted and exactly under the new part, Mute Part undoable, one undo restores the older part); punch crop; a loop
  take playing the second pass's file, the first pass kept; save and reopen; a stalled writer, where the take stops on
  overflow, the notice names the bar and the file holds 288 512 contiguous samples (6.0 s); a full disk with its own
  cause. **Allocations on the device thread: 0 while playing, 0 while recording.**
- Updated expectations: the command count (469 with Mute Part), the audio track's arm (TrackKinds), the part menus'
  rows, the Record button title.
- `TransportTests --recording` (native CoreMIDI, D15/D19/D66 MIDI recording) and `--takes`: PASS.
- Kit: `ComposerStyleTests UI/ComposerStyleKit <out>`: PASS (with the `muted` and `layers` glyphs).
- Not verified: the native GUI (arm on several audio tracks, the live waveform, the muted drawing and the notice in
  the running app, compared with the board), listening, a physical interface (recorded content and placement against
  the click, dropouts at 64/128 samples), a real disk that fills or fails, a device swap during a take, MIDI and audio
  recording together in one pass (needs CoreMIDI and the hosted device in the same test; the code path is shared), and
  a review of the real-time patch by a second model (done in the main agent only, as AGENTS asks).

## Non-goals

Takes, loop passes as takes and comping (D76); automatic or tape-style monitoring; recording audio into a
MIDI track; recording a plugin or bus output; formats other than WAV 24-bit; cleaning unused media;
retrospective audio record.
