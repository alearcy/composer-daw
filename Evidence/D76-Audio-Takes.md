# D76 — Audio takes with crossfaded comping · evidence

[Specification](../Specs/D76-Audio-Takes.md)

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
- Real-component renders compared with the boards: [take lanes](../Specs/Assets/D76/arrangement-audio-takes.png),
  [solo](../Specs/Assets/D76/arrangement-solo-take.png), [comp drag](../Specs/Assets/D76/arrangement-audio-comp-drag.png),
  [slip](../Specs/Assets/D76/lane-slip.png), [cut crossfade drag](../Specs/Assets/D76/cut-crossfade-drag.png),
  [refusal notice](../Specs/Assets/D76/flatten-notice.png). Same placement, states and colours as boards 1 and 2 (A–E);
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
