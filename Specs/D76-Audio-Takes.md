# D76 — Audio takes with crossfaded comping

Status: DONE 2026-11-18 — automated session, render and UI checks pass; comping, crossfades and undo after Flatten
confirmed by the user in the app ("ok funziona, chiudi D76"). Spec approved by the user 2026-11-18 ("Approvo, fai mockup"). Mockup
[D76 Audio Takes](https://claude.ai/artifact/JKNV66j8GWMpR5oepq6Msz) (boards "D76 · Audio takes in the arrangement" and
"D76 · Gestures, menus and states") approved by the user 2026-11-18 ("Approvo"), with two details the boards add:
the refusal notice's primary button runs Flatten Comp, and while a take is soloed the part on the track shows an
`accent` caption "Solo Take n".

## Purpose and predecessors

Keep alternative audio performances as takes and assemble the best one by selecting ranges, with a
crossfade at every cut. Extends [D106](D106-Audio-Recording.md) (audio recording, overlay of covered parts,
loop passes kept as files), [D66](D66-MIDI-Takes.md) (record modes, take lanes, comp by selection, cut drag,
lane names and heights, take actions), [D70](D70-Fades-And-Crossfades.md) (crossfades and their shapes),
[D100](D100-MIDI-And-Audio-Tracks.md) (MIDI and audio tracks) and [D05](D05-Audio-Editing.md) (audio parts,
package media). Playlists in the sense of whole-track alternative versions are not part of this task.

## Interview — 2026-11-18

- "Playlists" are the take lanes: the passes become take lanes as in D66. No named whole-track versions.
- Record modes are D66's, global and per track, now also for audio: **Merge** = D106 today (new part on top,
  covered piece muted), **Replace** = the covered material goes, **New take** = take lanes.
- Each comp cut has an equal-power crossfade of a default length (project setting), adjustable by dragging on
  the single cut; its shape changes as in D70.
- Tracks recorded in the same pass form a take group: a comp on one applies to all of them, phase-locked. The
  link can be dissolved.
- Flatten comp is non-destructive: the comp becomes ordinary parts on the original files, crossfades kept. No
  new file; the other takes leave the model, their files stay in `Audio/`.
- Comp ranges and cuts snap to the grid, Alt free (sample precision); the crossfade is centred on the cut.
- On a MIDI track with audio parts (D100), MIDI and audio takes share the take lanes: lane n shows take n of
  every part, with the lane's name and height (D66).
- On a take lane: slip the take's audio inside the part, a gain per take, and listen to one take alone without
  changing the comp.

## Behaviour

### Record modes for audio

- The effective mode (D66: the track's mode, or the global one when the track is on Global) applies to every
  recorded audio track of the pass. MIDI keeps D66's rules unchanged.
- **Merge**: D106 unchanged. Loop: the part plays the last complete pass.
- **Replace**: as Merge, but the covered pieces are removed instead of muted (their files stay). Loop: the last
  complete pass replaces the loop range. A track that recorded nothing removes nothing.
- **New take**: the recording becomes a new take of the audio part under it. A recorded range touching several
  audio parts of the track first joins them into one part; their content and the gaps between them become take
  1. The part grows to cover the recorded range; older takes are silent in the grown span. On empty space a new
  ordinary part is created. Loop: one take per complete pass (D106's pass files), in one part covering the loop
  range, the last pass active. Punch: the take covers the punch range.
- A new take becomes active over its recorded range; the rest of the comp is unchanged.
- Stop commits the whole pass (audio and MIDI, takes, joins, comp) as one undo step "Record" (D106).

### Takes and comp

- A take is what one pass recorded on that part: one or more audio regions (file, source offset, position,
  length); take 1 of a joined part keeps its former parts as regions, including their gains, fades and
  crossfades within it.
- A part with two or more takes plays its comp: sections, each a time range assigned to one take. Inside a
  section the active take plays; where that take has no audio the comp is silent.
- **Comp crossfade**: every cut between two sections plays an equal-power crossfade centred on the cut. Default
  length: project setting **Comp crossfade**, 10 ms, value slider 0–200 ms (0 = hard cut), saved with the
  project, undoable. A cut keeps the default until its own length is dragged; then it keeps its own. Shape from
  the D70 crossfade shape commands (Equal power / Equal gain) on the cut under the pointer. A crossfade never
  extends past the neighbouring cut's crossfade or the part's edges; it shortens to fit.
- Take lanes, the "T n" chip, comp by Select drag, dragging a cut, Use whole take, Delete take, Flatten comp,
  Take to new track, lane names and heights: as D66, for audio parts too. On a hybrid MIDI track one lane set
  serves both kinds.
- **Flatten comp** turns the comp into ordinary audio parts: one per section (per region inside a section), at
  the same times, the cut crossfades becoming D70 crossfades of the same length and shape. Take to new track
  creates an audio track (D100) holding the take's regions as ordinary parts.
- Delete take and Flatten remove takes from the model only; files are never deleted.
- **Cut drag**: as D66 (clamped at the neighbouring cut, one grid step minimum; Alt free with sample precision).
  On the part in the track row the cut shows the D70 crossfade X; dragging its edge changes only that cut's
  length, one undo step "Comp crossfade", with a readout chip in ms.

### On a take lane

- **Slip**: Cmd-drag on a take's audio on a lane moves that take's audio inside the part without moving the part
  or the comp; snapped to the grid, Cmd-Alt free. One undo step "Slip take". Audio slid beyond the take's file
  is silence.
- **Take gain**: a value slider in the lane header, −30 to +12 dB, 0.1 dB steps, double-click resets to 0 dB.
  Applies to that take wherever it plays, in every part of the lane (the lane owns it, like the name). One undo
  step "Take gain". Shown as a readout chip on the lane when not 0 dB.
- **Solo take**: an S glyph toggle in the lane header. While on, the track plays that take over the whole of
  every part instead of the comp; one solo lane per track; another lane's S moves it. View state only: not
  saved, not undoable, the comp is unchanged. It ends on any comp edit of the track or by toggling. The lane
  header shows the S lit (`accent`) and the comp sections of the other lanes dimmed.
- Fades on the part's outer edges (D70), move, copy, duplicate, split (every take and the comp split), resize,
  delete, mute and Region automation work on a part with takes as on any part.
- D05 processing (reverse, normalise, gain-to-file), D73 quantise and D75 stretch are refused on a part with
  takes with the reason "Flatten the comp first". The audio editor panel shows the comp read-only.

### Take groups

- Audio tracks recorded in the same New take pass form one take group (MIDI is not included). Their parts made
  by that pass share take indices and the comp: a comp drag, cut move, cut crossfade length, Use whole take,
  Delete take and Flatten on any member act on all members, in one undo step. Slip, take gain and solo stay per
  track.
- A later New take pass onto a group's parts joins the group again when all its members record; if only some
  do, the pass leaves the group: the recorded tracks get their take, their parts are unlinked from the rest
  first (one undo step, the notice "Strings Hi, Strings Lo: unlinked from their take group").
- **Unlink takes** (part menu and command) dissolves the group of the selected parts; each keeps its comp.
- The lane header shows a link glyph with the number of linked tracks while a group exists.

## Commands

All in the shared registry, Actions list, Commands search, assignable keys (unassigned by default), live
bindings in menus and tooltips. Existing D66 commands extend to audio parts. New:

- Solo Take (focused take lane), Unlink Takes (selected parts in a group), Comp Crossfade Shape: Equal Power /
  Equal Gain on the cut under the pointer (the D70 Crossfade Shape commands extended to cuts).
- Take gain and the Comp crossfade setting are value sliders; Reset Take Gain is a command.

## Architecture

- Tracktion's own takes and `WaveCompManager` are not used: it renders the comp into a new file asynchronously,
  with one crossfade length for the whole comp, and choosing a file take deletes files (D106).
- The comp plays through ordinary Tracktion audio clips: for each section (and region in it) one clip on the
  take's file, with the take's slip and gain, overlapping its neighbour by the cut's crossfade and given the
  D70 fade pair across it. Playback, render, PDC and the D70 anti-click path are unchanged; **no new real-time
  code**. The clips carry a `composerTakePart` identity; the arrangement draws, selects, moves, splits, resizes
  and deletes them as one part.
- Take material (regions per take, slip), sections, cut crossfade lengths and shapes live in a `COMPOSER_TAKES`
  child of the part's first clip (the D66 child, with audio regions). Lane gains join `COMPOSER_TAKE_LANES`.
  Group membership: a `composerTakeGroup` identity on the part. Every comp edit regenerates the part's clips
  from this state inside the same undo transaction.
- Recording keeps D106's capture; modes are applied at Stop on the message thread, extending D106's placement.
- Solo take swaps the part's clips outside the undo history and restores them at the end; saving while a solo
  is on saves the comp.
- Schema 3 (the shared D61–D66/D76 bump). Projects without the new properties open unchanged.

## UI

To design in Claude Design and approve before implementation: audio take lanes (waveforms, active and dimmed
sections, take gain slider and chip, S toggle, link glyph), the part in the track row with cut crossfades and
the length drag, the slip gesture, the record-mode surfaces for audio, the refusal reason, the Comp crossfade
setting. `UI/Library/views/track-lanes.md` is updated with the code.

## Acceptance

1. Merge records as D106; Replace removes the covered pieces (files kept); New take adds take 2 active over the
   recorded range, joins touched parts, creates an ordinary part on empty space; loop New take makes one take
   per complete pass; punch limits the take.
2. Comp by Select drag and Use whole take play the expected take; each cut crossfades with equal power at the
   project length, sample-checked in a render; a dragged cut length and a shape change apply to that cut only;
   0 ms is a hard cut; crossfades shorten to fit.
3. Cut drag snaps to the grid, Alt free; the attached crossfade moves with it.
4. Slip, take gain and Solo take: render matches; solo leaves the comp and undo history untouched.
5. Two audio tracks recorded together comp together, sample-aligned in the render; Unlink dissolves the group;
   a partial pass unlinks with the notice.
6. Flatten yields ordinary parts and D70 crossfades rendering identically to the comp; Take to new track; Delete
   take; no file deleted.
7. Hybrid MIDI track: MIDI and audio takes on the same lanes; D66 behaviour unchanged.
8. Part operations keep takes; refused processing gives the reason.
9. One undo step per action, redo; save/reopen keeps takes, comp, cut lengths and shapes, slip, gains, groups;
   an older project opens unchanged.
10. Commands in Actions/Commands search with assignable keys; menus/tooltips show live bindings.
11. Real-component snapshots compared with the approved boards.

Proof: pure comp/clip-generation checks, hosted-device recording checks in `TransportTests --audio-recording`
for the modes with loop and punch, render sample checks, command checks, build and full CTest. GUI gestures,
listening and a physical interface remain separate user evidence.

## Non-goals

Whole-track playlists; a rendered comp file; take comping across tracks not recorded together; automatic
alignment of takes; tape-style loop record of MIDI and audio into one group; cleaning unused media.

## Implementation — 2026-11-18

- `Source/AudioTakes.h` (pure): the host's state (takes of regions with slip, comp sections with each cut's own
  crossfade and shape) in *content seconds* (from the host's start minus its offset, so move, trim and split carry
  it); comp steps, fitted crossfades (each at most its neighbouring sections), the segments a comp or a solo plays.
- `Source/ProjectSessionAudioTakes.cpp`: hosts (`COMPOSER_TAKES` on a wave clip, Tracktion `disabled` so it builds no
  playback node) and their segments (ordinary wave clips with `composerTakeSegment` = the host's id), rebuilt by
  `reconcileAudioTakes` inside the edit's undo step (existing segments updated in place, new ones filled before they
  join the track, orphans removed). It runs at the end of `reconcileCrossfades` (every D70 overlap edit: move, resize,
  trim, split, paste, duplicate, delete, mute, block edits), after every fade edit and every comp edit. Queries for
  drawing, crossfade length and shape per cut, the project default, slip, lane gain (`COMPOSER_TAKE_LANES` `gain`),
  solo (view state outside the history; ended before undo, redo, save and any comp edit), groups
  (`composerTakeGroup`), joining touched parts, flattening (segments become parts with remembered D70 crossfades),
  Take to new track on a new audio track, the refusal text.
- `ProjectSessionTakes.cpp`: the D66 queries and edits answer audio hosts too (counts, ranges, cuts, Comp take,
  Move comp cut, Use whole take, Delete take, Flatten, Take to new track; Edit take refuses). Track record modes now
  apply to audio tracks.
- `ProjectSessionRecording.cpp` (Stop): the effective mode per recorded track: Merge as D106, Replace removes the
  covered pieces, New take joins the touched parts into a host and adds one take per complete pass (D106's pass
  files), the last playing over its range; tracks recorded together form a group, a group that recorded partly is
  left with the notice.
- Segments are excluded from parts (`readParts`, `findAnyPart`), D70 overlaps and the recording overlap.
  `playedLength` of a host reaches as far as its takes. Copies (paste, duplicate) leave the group.
- Refused with "<part> has takes. Flatten the comp first.": D05/D72 reverse, gain, normalise, strip silence; D73
  transients, quantise, slice; D71 stretch; D75 part stretch mode; D104 part slip; D87 ARA.
- UI: `Arrangement` (lane header S and gain, link glyph; lane waveforms; the comp on the part with cut X or D70-style
  crossfade, edge drag, solo caption; Cmd slip on a lane; the lane ▾ and part Takes menus; shape commands on the cut
  pointed at last), `MainComponent` (the takes NoticeBox: refusal with Flatten Comp, unlink after a pass; Settings ›
  Editing › Comp crossfade value slider; audio editor skips parts with takes), `ChannelStrip` (Record row on audio
  tracks), `Commands.h`/`MainCommands.cpp` (five actions appended: Takes: Solo Take, Takes: Reset Take Gain, Takes:
  Unlink takes, Comp Crossfade Shape: Equal Power / Equal Gain; unassigned). `UI/Library/views/track-lanes.md` updated.
- No real-time code changed: the comp plays through Tracktion's clip, fade and render paths.

Resolved differences from the approved text and boards:

- The take gain is the kit value slider (groove, cap, value text to its right, 122 px), not the board's 72 × 16
  slider with centred text.
- The comp crossfade default is in Settings › Editing beside Anti-click fades, stored in the document (not a
  separate Project settings page, which the app does not have).
- The shape of a cut has its own two commands, Comp Crossfade Shape: Equal Power / Equal Gain (on the cut pressed or
  pointed at last), rather than overloading D70's Crossfade Shape commands, which act on selected parts.
- Saving ends a solo (the document keeps the comp).
- The audio editor panel does not show a part with takes (as for ARA parts): its own file is only take 1; the
  read-only comp view of the text is not implemented.
- The refusal also covers D71 stretch, D104 part slip, D87 ARA and the D72 gain commands.
- A part's crossfade readout chip sits inside the part (its drawing is clipped to it).

## Evidence — 2026-11-18

Debug macOS arm64, Tracktion 3.5.0 / JUCE 9.0.5 (`.dependencies/tracktion_engine`):

- `rtk proxy cmake --build build-tracktion-matched --parallel 8` — PASS.
- `rtk proxy ctest -j 4` in `build-tracktion-matched` — **44/44 passed**, with two new tests:
  - `AudioTakes` (`TransportTests --audio-takes`, `Tests/AudioTakesChecks.h`, hosted software device 4 in / 4 out,
    48 kHz / 128): the model (comp steps, own and default crossfades centred on cuts, fitting, slip, lane gain, solo,
    delete, state round trip); global New take: a single pass on empty space stays ordinary, a second pass gives each
    track one part with two takes, linked; one undo step; comp on Violin followed by Room; offline renders checked
    sample by sample against the takes' files: the 10 ms Equal power crossfade across a cut, the way back, a 100 ms
    Equal gain cut, the default reaching only cuts without their own length (undoable), slip by 50 ms, take gain
    −6 dB, solo (no undo step) and back; a moved cut keeps its crossfade; Flatten gives three ordinary parts per
    linked track whose render equals the comp's (worst difference 0); unlink; a pass without Room unlinks Violin with
    its notice, taken once; Delete take down to one take flattens; Take to new track; save and reopen (takes, gains,
    a cut's own 50 ms); Replace removes the covered pieces, nothing muted; loop New take on a track's own mode: two
    complete passes, two takes, the last playing.
  - `AudioTakesUI` (`ProjectSessionTests --audio-takes-ui`, `Tests/AudioTakesUIChecks.h`, real `MainComponent`):
    segments are not parts; lanes show S and the gain; S solos and returns; the gain slider writes "Take gain"; a
    Select drag on an audio lane comps both linked parts; Cmd-drag slips, snapped, one undo step; at high zoom a cut
    edge shows the resize cursor, its drag sets that cut's length ("Comp crossfade"); Comp Crossfade Shape: Equal Gain
    on the pointed cut; Reverse on a part with takes is refused with the Flatten notice; Solo Take is a registry
    command, unassigned.
- `CommandChecks`: 496 actions; the five D76 actions searchable, unassigned, unavailable without takes, Solo Take
  takes an assigned key.
- `TransportTests --takes`, `--recording`, `--capture` (CoreMIDI, outside the sandbox) — PASS (D66/D15/D65 unchanged).
- Real-component renders compared with the boards: [take lanes](Assets/D76/arrangement-audio-takes.png),
  [solo](Assets/D76/arrangement-solo-take.png), [comp drag](Assets/D76/arrangement-audio-comp-drag.png),
  [slip](Assets/D76/lane-slip.png), [cut crossfade drag](Assets/D76/cut-crossfade-drag.png),
  [refusal notice](Assets/D76/flatten-notice.png). Same placement, states and colours as boards 1 and 2 (A–E);
  differences above.

Persistence and concurrency review (main agent, not a second model): segments are rebuilt only on the message thread
inside the same undo transaction as the edit that changed their host (solo outside it, and ended before any history
move or save, so the history never holds a solo). Playback reads only Tracktion clips; a host is skipped by Tracktion's
own `disabled` check at graph build. Saved segments are plain wave clips and the host is disabled, so a document opened
by an earlier build plays the comp unchanged. Media: Save As copies the whole `Audio/` folder, so takes outside the comp
keep their files.

Known limits:

- Audio New take and Replace do not silence the covered audio while recording (D106 Merge behaviour); D66 does for MIDI.
- The missing-media notice and relink look at playing parts only: a missing file used only by a take outside the comp
  is not listed.
- Arrangement block duplicates of a linked part stay in its group (paste and duplicate leave it).

Not verified: GUI launch and gestures in the running app, listening, a physical interface recording several tracks
with New take, very long or dense comps (segment rebuild cost), a second-model review of the persistence design.

## Report: no undo after Flatten comp — 2026-11-18

Reported by the user: after Flatten comp from the part's Takes menu, Undo showed no visible change. Not reproduced:
`ProjectSessionTests --audio-takes-ui` now flattens through the Flatten comp command, the part's Takes menu and, after
save and reopen, the menu again, then undoes through the Undo command and Cmd+Z on the timeline; each time the step is
"Flatten comp" and the part comes back with its takes (one part, takes and comp intact). The flattened parts draw the
same waveform as the comp, so the visible difference is the caption ("· 3 takes"), the dashed cuts and captions, the
T chip and the take lanes. Resolved 2026-11-18: the user confirmed Undo works ("ok undu funziona").
