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

## Evidence

[History and evidence](../Evidence/D76-Audio-Takes.md).
