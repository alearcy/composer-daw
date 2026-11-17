# D73 — Audio quantise: warp or slice at transients, in a dedicated audio editor

Status: DONE 2026-11-17 — user acceptance after app use ("chiudi d73"), including acceptance feedback 1–6 and the
unused warped copies cleanup. Automated session, render and window checks pass. APPROVED 2026-11-15 ("Approvo"), including the three open points with their recommendations (stretch the
earlier piece to fill a Slice gap, our own onset detector, stacked lanes per part); mockup approved 2026-11-15 ("Approvo"), its proposed default bindings
included.
Interview 2026-11-15.
Mockup (Claude Design, approved 2026-11-15): https://claude.ai/artifact/8YZXAVuvF7p8Nz1atwwJSL — board 1 the audio editor
with a Warp quantize preview, board 2 a phase-coherent group with Slice and guide Overheads, board 3 close-ups
(transient band, warp marker drag, live Sensitivity, preparing and empty states) and the Slice result on the
arrangement, board 4 Commands search, the audio part menu, the ARA question and status messages.
Builds on [D05](D05-Audio-Editing.md) (audio parts locked to real time, the waveform, "double-click opens no
editor"), [D71](D71-Part-Edge-Time-Stretch.md) (Signalsmith stretch, the ratio stored on the part, prepared
stretching), [D70](D70-Fades-And-Crossfades.md) (crossfades), [D72](D72-Strip-Silence-Normalise-Reverse.md)
(the off-thread analysis job in `AudioAnalysis`), [D102](D102-MIDI-Functions.md) (the Quantize section and its
preview), [D87](D87-ARA-Support.md) (the lower panel's Editor content for ARA parts, *Render ARA edits first?*),
[D105](D105-Sample-Zoom.md) (sample-level zoom) and [D17](D17-Commands-And-Keybindings.md) (commands).
Groove extraction and apply were split off to D107 (Nice to have, composer 2026-11-15).

## Interview (2026-11-15)

- **Method**: both, chosen per operation. **Warp**: warp markers at the transients stretch each stretch of
  audio so every attack lands on the grid; the part stays one part. **Slice**: the part is cut at the
  transients and the pieces move to the grid.
- **Surface**: a **dedicated audio editor** in the lower panel's Editor tab, where the piano roll is for MIDI and
  the plugin's view is for ARA. It shows a large waveform with the shared rulers and grid, the detected
  transients with a live **Sensitivity**, hand-editable **transients** (add, move, remove) and hand-editable
  **warp markers** (add, drag to stretch, remove), besides automatic quantise.
- **Parameters**: the same as D102's Quantize — grid and feel, Strength, Swing, Window, Dead zone — with live
  preview, Apply/Cancel and one undo step; plus Method (Warp · Slice) and Sensitivity.
- **Several parts at once** (section or drum multitrack): **phase-coherent group**. One **guide part** gives
  the transients (default: the active part); every selected part is warped or sliced identically, so no phase
  drift appears between microphones.
- **Slice gaps and overlaps**: short crossfades at the cuts (adjustable, default 5 ms); gaps are filled,
  overlaps are trimmed (see open point 1 on how a gap is filled).
- **Slice result**: separate audio parts in the arrangement, as a Split at each cut, with D70 crossfades between
  adjacent pieces; one undo step.
- **ARA and stretched parts**: an ARA part opens the ARA editor as today; Quantize audio on it asks *Render ARA
  edits first?* as Reverse does. A part stretched at its edges (D71) keeps its ratio; warp markers work on top.
- **Opening**: as the piano roll — double-click on an audio part, Return (Open part) or Toggle editor shows the
  audio editor for the active audio part.
- **Out**: groove extraction/apply and a groove library (D107); stretch algorithm choice (D75); takes (D76).

## Behaviour

### The audio editor

- Shown in the Editor tab while the active arrangement part is a plain (non-ARA) audio part and no MIDI part is
  active. With several audio parts selected it shows one lane per part, stacked, in track order; the guide
  part's lane is marked. The panel keeps its own height, as the ARA editor does.
- **Header** as the ARA editor's (28 px): the track colour strip, "Audio", the track and the parts.
- **Rulers and grid** are the piano roll's ([timeline rulers](../UI/Library/views/timeline-rulers.md)), on the
  arrangement's time axis, with the same zoom and scroll bars; zoom reaches sample level as D105.
- **Waveform**: D05's smooth filled waveform in the track colour, drawn through the part's warp map, so it moves
  live while a marker is dragged or a preview runs.
- **Transient band**: a thin band over each lane with one tick per transient. Detected ticks and hand-placed
  ticks look different (mockup). Click adds a transient, drag moves one, Delete or Option-click removes the
  selected ones. Hand edits survive a Sensitivity change; detection only adds or removes detected ticks.
- **Warp markers**: handles at the top of the lane. Double-click in the waveform adds one (snapped to the nearest
  transient within a few pixels, Alt free); dragging a marker moves its source moment in time and stretches the
  audio on both sides; Delete removes the selected markers. Markers never cross their neighbours.
- **Functions drawer**: the D102 drawer at the editor's left edge, reused, with one section, **Quantize**:
  Method (Warp · Slice raised choices), Sensitivity, grid/feel, Strength, Swing, Window, Dead zone, and for Slice
  the Crossfade length; then **Guide** (the guide part's name, a menu to choose another) when a group is shown.
  All numbers are value sliders. Preview, Apply, Cancel and the PREVIEW badge behave as in D102.

### Detection

- Runs off the message thread in the D72 analysis job, over the part's visible region of its file, and caches
  per file and sensitivity. While it runs the transient band shows the sweep bar; nothing blocks editing.
- (Superseded by Acceptance feedback 5: a per-part threshold in dB and per-part guide flags.) Sensitivity 0–100 %, default 50 %. The detected list is stored on the part with the hand edits, so reopen,
  undo and render see the same transients without detection running again.

### Quantise

- **Warp**: one warp marker per transient (guide part's transients for a group), each moved toward its nearest
  grid line by Strength, with Swing, Window and Dead zone as D102. Existing hand-placed warp markers are kept and
  moved like the others. The part's length does not change; its start and end stay anchored.
- **Slice**: the part is split at each transient (a cut a few ms before the attack, mockup), each piece moves
  toward its line as above, adjacent pieces get a crossfade of the chosen length, overlaps are trimmed and gaps
  filled. With a group every part is cut at the same moments and its pieces move by the same amounts.
- Both in one undo step named *Quantize audio*. The preview plays: Warp through the prepared stretch (a short
  preparing bar as D71 while it renders), Slice immediately.
- **Reset warp** removes every warp marker of the selected parts (one undo step).

### Persistence and engine

- **Engine (composer, 2026-11-15: "Render nostro (A)")**. A render probe showed Tracktion's warp unusable for our
  parts in this pairing: its prepared path builds the segments from the info of a file not yet rendered (our parts
  reference a file, not a Tracktion project item) and wrote one burst at 2.15 s for three at 0.53/1.02/1.47 s; its
  real-time path passes the warp map only to tempo-synced clips (ours are locked to real time, D05); a reversed
  clip renders its reverse and ignores the warp. So the warp is ours: the markers (file seconds → warped seconds)
  and the original file reference are stored on the part; a background job stretches each stretch between two
  markers through Signalsmith (pitch preserved) into a warped file in the project's media, written under a
  hidden name and renamed; the part plays that file. While it is prepared the part plays silent with the D71
  preparing bar. D71's ratio and D72's reverse apply on top of the warped file. Reset warp returns the original
  file. A warped file missing on reopen is rendered again from the original.
- Transients are a child of the part's state in file seconds. Old projects open unchanged; no `.composer` schema
  bump (part state, as D71).
- Render matches playback.

### Commands (D17)

Registry commands in Actions, Commands search, menus with live bindings, each assignable: *Quantize audio*
(opens the drawer's section, or applies with the drawer's values when it is open), *Reset warp*, *Add warp
marker at playhead*, *Delete selected markers*, *Add transient at playhead*, *Guide part* (a toggle since feedback 5). Enabled with an
audio scope and not while recording. *Open part* and *Toggle editor* now open the audio editor for audio parts.

### Edge cases

- No transients found: "No transients above the threshold — lower it." (was "…lower the Sensitivity" before feedback 5) Nothing to move: "Nothing to quantize."
- ARA part: *Render ARA edits first?* before Quantize audio; a part whose ARA plugin is unavailable is refused in
  the status row.
- Reversed part: transients are found in the played direction.
- Group whose parts do not overlap the guide's range in time: parts outside it are left unchanged and the status
  says how many.
- Recording, or a part being prepared (D71): commands are unavailable.

## Open points (recommendations first)

1. **How Slice fills a gap.** Extending the earlier piece's tail plays the source audio that follows its cut —
   the start of the moved attack — so the attack would sound twice. Recommendation: **stretch the earlier piece**
   to close the gap (D71 ratio on that piece, pitch preserved), and trim on overlaps; extending the tail only up to
   the next cut's pre-roll is the fallback when the stretch would exceed 400 %.
2. **Detector.** Tracktion's `TransientDetectionJob` has a fixed sensitivity of 0.5 and no hand edits.
   Recommendation: our own onset detector (energy/spectral-flux) in `AudioAnalysis`, pure and tested, feeding the
   transient list; Tracktion's warp markers for playback only.
3. **Lane per part for groups.** Recommendation: stacked lanes, each 96 px minimum, the guide first; above eight
   parts the lanes scroll.

## UI

Mockup in Claude Design before implementation (audio surfaces are designed in `UI/` first): editor with one lane
and with a group, the transient band and warp handles, the drawer with Warp and Slice, a Slice result on the
arrangement, the ARA question, Commands search. The library gains `views/audio-editor.md`; the D102 drawer moves
into the kit if a second surface reuses it.

## Implementation (2026-11-15)

- **Pure** (`Source/AudioQuantise.h/.cpp`, `composer::audioQuantise`): `detectOnsets` (mono sum, first-difference
  energy in 512-sample frames at a 128 hop, a 12 → 2 dB rise and a 30 → 70 dB floor across Sensitivity 0 → 1,
  30 ms apart, refined to the first sample above a tenth of the attack's peak; a reversed part is read backwards);
  `normalised`, `warpOf`, `sourceOf`, `warpKey`; `renderWarp` (Signalsmith Stretch from Tracktion's bundled copy,
  fed as one stream: primed by `outputSeek`, the input kept `inputLatency` ahead of where the output's latency
  puts it, then each marker's window — 8 ms before to 40 ms after, never past the midpoint to a neighbour — is the
  source itself blended in with 3 ms fades, so attacks keep their samples and land exactly); `slicePlan`.
- **Session** (`Source/ProjectSessionQuantise.cpp`): detected transients are two part properties written without
  undo (a child written without undo would shift the indices the undo history removes children by — found by
  the session checks); hand edits are the `COMPOSER_TRANSIENTS` child (hand `T`, removed-detected `X`), under
  undo. The warp is the `COMPOSER_WARP` child (the original reference and `M` markers); the part's source is
  `Audio/<stem> warp <key>.wav`, rendered by `AudioQuantiseJobs` (one thread per render or detection, collected by
  a message-thread timer, renamed into place, `sourceMediaChanged`; a render nobody references any more is
  cancelled). `audioPart()` reports a missing warped copy as preparing and asks for it, so undo, redo and reopen
  render what they need. Quantize: the guide's transients in project seconds → D102's `midifn::quantize` on their
  beats → Warp: per part a marker at the source under each guide attack, sent to the warped seconds under its
  target, plus the part's two edges, keeping other markers; Slice: `splitClip` at the plan's cuts, pieces moved
  (offset kept), an overlap trimmed, a gap closed by **warping the earlier piece longer** (`lengthenByWarp`,
  exact), D71's stretch only for a reversed piece or one too long for its file, each later piece reaching back the
  crossfade, then `reconcileCrossfades`. Preview as D102 (`previewAudioQuantise`, apply, cancel).
- **Window**: `AudioEditorPanel` (+ `AudioEditorDrawer.h`) in `MainComponent` beside the ARA editor
  (`audioEditorPart`, `audioEditorParts`, `audioEditorShown`); double-click on any part opens its editor; Open
  part and Toggle editor include plain audio parts. Commands (`Commands.h`, contiguous after `mutePart`, the part
  menu's range now ends at `setGuidePart`): `quantizeAudio` (⌥Q), `resetWarp`, `addWarpMarkerAtPlayhead` (⌥⇧M),
  `addTransientAtPlayhead` (⌥⇧T), `deleteAudioMarkers` (the panel's Delete), `setGuidePart`; the audio part menu
  lists Quantize Audio…, Reset Warp and Guide Part (renamed from Set as Guide Part in feedback 5).

## Resolved points and differences

- **Engine**: our own render (above), approved 2026-11-15.
- **Slice gaps**: closed by our warp instead of D71's stretch — exact and click-free; D71 stays the fallback.
- **The drawer** is its own component with D102's anatomy and kit controls (the MIDI drawer's sections are
  MIDI-specific), not the MIDI drawer reused.
- **Detection precision**: one sample (the first non-zero sample of the rise); the warp lands attacks within one
  sample.
- Not drawn: the preview's ghost ticks and the group's dashed cut lines (the moved waveforms show the result);
  Dead zone in % as D102, not ms.

## Acceptance

- Double-click, Open part or Toggle editor on an audio part shows the audio editor; an ARA part still shows the
  ARA editor.
- Sensitivity changes the detected transients live; hand-added, moved and removed transients persist after a
  Sensitivity change, save and reopen.
- Hand warp markers stretch the audio audibly and in the waveform; save/reopen and render match playback.
- Warp quantize at 100 % puts every guide transient on the grid within one sample; Strength, Swing, Window, Dead
  zone match D102's results on the same times (automated).
- Slice quantize produces separate parts with crossfades, no gap and no double attack (listening).
- A group of multitrack parts stays sample-aligned after Warp and after Slice (automated null test against the
  guide's moves).
- Each operation is one undo step; every new action is in the registry, Actions, Commands search, with live
  bindings.
- Real-component snapshot compared with the approved mockup.

## Validation (2026-11-15)

Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `rtk cmake --build build-tracktion-matched --parallel 8` succeeded; `rtk proxy ctest --test-dir build-tracktion-matched
  -j4` passed 39/39, including the three new tests. The window tests print the same JUCE assertions as before
  (`juce_String.cpp:314`, `juce_PopupMenu.cpp:1953`, `juce_MainMenu_mac.mm:731`). One run under load failed
  AudioProcessSession once; it passed on rerun and in the next full run (not related to D73's files).
- `AudioQuantiseSession` (`ProjectSessionTests --audio-quantise`): three bursts at 0.53/1.02/1.47 s detected
  within one sample; a hand transient, a removed detected one that stays removed after a new detection at 80 %, a
  moved one, undo of both; Warp at 1/8 (120 bpm) moves three attacks onto 0.5/1.0/1.5 s, edges kept, the warped
  copy rendered and played, nothing left to move afterwards, one undo step, redo, Reset warp to the original and
  its undo; save, delete the warped copy, reopen: markers and transients back, the copy rendered again; a preview
  at 50 % moves halfway, recomputes at 100 %, Cancel restores, an applied preview is one undo step; Slice gives
  four pieces with each attack on the grid, 5 ms crossfades at the cuts, a gap closed by warping the earlier
  piece, one undo step; a two-part group warps by the guide's moves at every guide attack and slices both parts
  at the same moments; refusals.
- `AudioQuantisePlayback` (`TransportTests --audio-quantise`): the renderer alone lands the three attacks at
  0.5000/1.0000/1.5000 s; through the session, Warp renders them there and Slice too, three attacks only (no
  double attack in the crossfades).
- `AudioQuantiseUI` (`ProjectSessionTests --audio-quantise-ui [folder]`): Open part shows the audio editor for a
  plain audio part and detects 14 attacks on first show; Toggle editor hides and shows it; a band click adds a
  hand transient, a click selects, Delete removes; a double-click adds a warp marker snapped to the nearest
  transient, one undo step; a grid change previews Warp, Cancel restores, Strength previews and Quantize audio
  (registry) applies it as one undo step; two parts show two lanes with the active part as guide, Slice previews
  both and Cancel joins them; the audio part menu rows, Commands search, the default bindings, Add warp marker at
  playhead and Reset warp through the registry.
- Exact lists updated: 475 registered actions (`CommandChecks`), the audio part menu with the D73 rows and a
  double-click that now opens the editor (`AudioEditingUIChecks`).
- **Found and fixed**: `AudioQuantise.cpp` instantiated Signalsmith's inline templates unoptimised and the
  linker used that copy for D71 too (a minute prepared in 9.9 s instead of 0.6 s); the file is now built `-O3`
  like Tracktion's stretcher (StretchPlayback back to 579 ms).
- **Real-component snapshots** (`UI/Library/snapshots/audio-editor.png`, `audio-editor-group.png`,
  `audio-slice-arrangement.png`) compared with boards 1–3: header, drawer rows and order, transient band, warp
  handles and dashed lines, the guide chip and the Slice preview match; the differences are listed above.
- **Measured, outside D73**: D71's prepared stretch plays attacks late — a plain part at 200 % puts 0.53/1.02/1.47 s
  at 1.2385/2.2185/3.1185 s instead of 1.06/2.04/2.94 s (about +0.18 s), and a warped part stretched to 200 %
  likewise. D73 does not rely on it (Slice closes gaps with its own warp); a D71 fix is separate work.
- **Not verified**: listening and hand-driven use in the running app by the composer; an ARA part with Melodyne
  (not installed here): Quantize audio on an ARA part asks D87's *Render ARA edits first?* (**Render and Quantize ↩**)
  through the same `afterAraRender` as Reverse, unexercised without the plugin.

## Remaining gaps

- None known. (Closed 2026-11-17: warped copies no longer referenced stayed in the package's Audio/ folder.)

## Unused warped copies — 2026-11-17

Every save, once the document is written, deletes from its Audio/ folder the files named like a warped copy
("<stem> warp <hex key>.wav", or a render's hidden ".….rendering" left by a crash) that the saved edit does not
name, that no part expects and that no render in flight writes (`removeUnusedWarpCopies`). Originals, recordings
and other media are never touched; Save As cleans the new package only, so the earlier document keeps what it
names. A copy undo or redo names again is rendered again, as on reopen, while the copy playing now (or the
original) keeps playing. Checked in `AudioQuantiseSession` (a planted stale copy and a crash leftover go, the
playing copy, the original and an imported "Time warp take.wav" stay, a render in flight keeps its hidden file);
`ctest` 39/39.


## Acceptance feedback — 2026-11-15

The composer, trying Warp in the app: "quando premo su Warp non sento più audio della parte"; "su editor audio non
posso posizionare il playhead"; "ogni volta che muovo un transiente mi ridisegna l'intera forma d'onda e se faccio
play non si sente".

- **Silence after Warp (root cause)**: the part references its warped copy before the copy exists; Tracktion's
  AudioFileManager cached that file as invalid, and every graph built afterwards (playback restarts on any edit,
  a transient move included) kept the part silent even once the copy was there. The render tests built a fresh
  graph only after the copy existed, so they missed it. Fix: when a copy lands, `forceFileUpdate` on it, then
  `sourceMediaChanged` and `restartPlayback`. Regression: `AudioQuantisePlayback` now builds a graph while the
  Warp copy and the Slice pieces' copies are missing, then renders the attacks on the grid (passes).
- **Playhead**: a press on the editor's Bars/Time rows locates the playhead, and a drag follows (D44's rulers).
  Checked in `AudioQuantiseUI`.
- **Transient edits during a preview**: the preview steps aside, the edit is its own undo step, the preview is
  recomputed from the edited transients (the waveform redraws with the new result and is silent only while the
  new copy is prepared). Checked in `AudioQuantiseUI` (move keeps the preview; undo removes the applied preview,
  then the move).
- `rtk proxy ctest --test-dir build-tracktion-matched -j4`: 39/39.
- Still to hear: how long a long part stays silent while a changed preview is prepared (the whole file is
  rendered again for every change).

## Acceptance feedback 2 — 2026-11-15: fluid marker edits

The composer: "il punto 3 è troppo marcato … a ogni spostamento di warp marker l'intera forma si ridisegnasse … mi
fa perdere troppo tempo e il workflow non è fluido". Every edit re-rendered the whole file, the part was silent
until then and the arrangement rebuilt its overview of the new copy. Changed (supersedes "plays silent with the
D71 preparing bar" in *Engine* above):

- **No silence**: only the markers are history. The part's source moves to a new copy (without undo) once that copy
  exists; until then the previous copy, or the original, keeps playing (`syncWarp`, called after every warp edit,
  undo, redo, open and from the part's view). The part is silent only when nothing exists to play (a copy deleted
  outside the app). Session check: right after Warp the original plays (`warpPending`, not preparing), then the copy.
- **Incremental render**: a new copy is rendered from the playing one: only the range where the map changed
  (`changedRange`: between the moved marker's neighbours), 0.25 s past both ends and blended over 10 ms, the rest
  copied. Render check: outside the range the copy is unchanged sample for sample, the moved attack lands within one
  sample. Measured on a minute of stereo audio (Debug app, renderer -O3): full render 341 ms, one marker moved
  157 ms (mostly the copy of the file).
- **Waveforms at once**: the arrangement draws a warped part from its original file's overview through the warp map
  (`AudioPartView.originalFile/warpMarkers`), as the audio editor already did, so nothing waits for the new copy.
- `rtk proxy ctest --test-dir build-tracktion-matched -j4`: 39/39.

## Acceptance feedback 3 — 2026-11-16: double-click in an audio selection

The composer selected every drum part and double-clicked the kick: the editor showed the kick alone. Cause:
`setActivePart` rebuilt the selection from `selectedParts()` (MIDI only), so with audio parts only it failed and the
double-click fell back to selecting the clicked part. Now it keeps `selectedArrangementParts()`, the session remembers
the active audio part (`activeArrangementPart`), and the editor takes a newly active part as guide. Regression in
`AudioQuantiseUI`; `ctest` 39/39.

## Acceptance feedback 4 — 2026-11-16: opening a selection, scrolling lanes

The composer: with the editor closed, a double-click on one of several selected parts opened that part alone; the
editor did not scroll vertically when the lanes outgrew it.

- **Double-click**: its first click collapses a multi-selection on release (D46's click-to-collapse), so the
  double-click saw one part. The timeline now keeps the selection that click collapsed for one second; a
  double-click on the same part restores it with that part active (and, in the audio editor, as guide). The earlier
  regression check called the double-click alone; the new one replays mouse down, up, down, double-click, up with
  the editor closed.
- **Vertical scroll**: lanes keep their 96-pixel minimum and, past the panel's height, scroll under the rulers and the
  transient band: the wheel scrolls them (Shift or a sideways swipe still moves in time), a scroll bar shows at the
  right. Checked in `AudioQuantiseUI`; `ctest` 39/39.

## Acceptance feedback 5 — 2026-11-16: guide toggles and a threshold

The composer found choosing the guide awkward (a menu in the drawer, the double-clicked part) and asked for a
toggle on every lane, the pressed ones being the guides, and for Sensitivity to work like strip silence's
threshold: two lines that open or close. Board 5 of the mockup was approved.

- **Guides** are a property of each part (`composerGuide`, saved, one undo step), toggled by the lane's Guide button
  or *Guide part* (registry, ticked in the part menu). Losing the selection, clicking one part or a MIDI part
  keeps them. The guides' transients merge (closer than 20 ms they count once) and the whole group moves by them;
  with no guide every part quantizes on its own transients (not phase-coherent; the readout says so). The
  request's `guide` field and the double-click's guide choice are gone: a double-click now only focuses the part.
- **Threshold** replaces Sensitivity. Detection runs once per part and stores every candidate with its peak (the
  largest sample in its first 30 ms, the level the waveform draws); a candidate counts when its peak reaches the
  part's threshold (`composerTransientThreshold`, dB, −30 by default, −60…0). Dragging the dashed pair changes it
  live without detecting again, then commits one undo step. An earlier detection (no peak stored) is detected again when the editor shows the part (composer, 2026-11-16: the threshold changed nothing on it); hand edits are kept.
  The detector's rise is fixed at 6 dB within 60 dB of the file's loudest frame.
- Composer, 2026-11-16: the threshold also has a **Threshold** value slider in the drawer (as D72's strip
  silence does), after Guides: the same value as the threshold lane's pair (the focused lane when its transients
  count, else the first guide). A slider drag follows live and is one undo step on release; a line drag moves the
  slider; an undo moves both.
- Checked: `AudioQuantiseSession` (no guide → each part's own attack on the grid; two guides merge; guide flag and
  threshold undo; a −26 dB ghost note counts at −30 dB, is ignored at −20 dB; the threshold stops at 0 dB);
  `AudioQuantiseUI` (a toggle per lane, both on then one off, the threshold dragged by mouse to the lane edge hides
  every attack and undoes in one step, guides survive a single-part selection, the part menu's tick and the
  registry toggle, the drawer slider following the line and the undo, the slider setting the threshold in one
  undo step); `ctest` 39/39. Snapshots regenerated: `audio-editor.png`, `audio-editor-group.png`.
- Not verified: the composer's hand use and listening.

## Acceptance feedback 6 — 2026-11-16: markers are the transients

The composer expected the warp markers to follow the threshold and found them independent: a marker existed only
after a quantize, and a later Apply kept the old ones. They asked that markers and transients coincide, quantize
only putting the user's chosen markers on the grid. Answers: one kind of point; after Apply the part stays as it is
until the next Apply; Apply always starts again from the original positions.

- **One kind of point.** A part's markers are its active transients: detected above the threshold, plus hand-placed,
  minus removed. The band's tick and the warp row's pentagon are the same point. The threshold, a click on empty
  band space, Option-click, Delete and a band drag change the markers immediately, and the header's
  "Warp · N markers" and the drawer's count follow (live while the threshold is dragged).
- **Two handles.** The band tick says *where in the audio* the marker grabs (a band drag moves its source,
  which also cancels any warp it had). The pentagon says *where in time* it plays (a warp-row drag stretches, as
  now). A double-click in the waveform adds a transient (snapped to a candidate within 6 px, Option free), so it is
  a marker like any other. Deleting a pentagon removes its transient.
- **Before any Apply** every marker plays where it is (no stretch). **Apply Warp** puts every active marker of the
  part on the grid from its original position, replacing the previous quantize and any pentagon drags. Strength,
  Swing, Window and Dead zone work as now; a marker left where it is by Window or Dead zone stays a marker.
- **After Apply** the part stays as it is: a newly active marker (threshold lowered, one added) appears where the
  audio is now and pulls nothing; a marker no longer active (threshold raised, one removed) stops pulling, so the
  audio between its neighbours relaxes. Raising the threshold back brings it back with its warp. The next Apply
  quantizes the whole active set again.
- **Slice** cuts at the active markers and moves the pieces to the grid, as now.
- **Groups.** A guide lane's markers are its own transients. With guides, every lane of the group warps at the
  guides' merged hits, so a non-guide lane shows its pentagons at those hits (phase-coherent), not at its own
  transients; its own transients stay visible only when it is the focused lane and there is no guide. With no
  guide each lane's markers are its own.
- **Compatibility.** A part saved with warp markers that match no active transient (an earlier Apply or a
  double-click) gets a hand transient at each of them once, when the editor first shows it, so it plays exactly
  as before.
- **Finding is separate from quantizing** (composer, 2026-11-16): the drawer has two sections. **Markers**: *Find
  markers* (registry command; detects the part again, hand edits kept; a part starts with no markers and is never
  detected on its own), Guides, Threshold, the count ("9 markers · 3 below the threshold") and *Slice at markers*
  (registry command: cuts every part at its active markers, nothing moves). **Quantize**: Method, Grid, Strength,
  Swing, Window, Dead zone, Crossfade, the preview, Cancel and Apply, dimmed with "Find or add markers first"
  while the parts have no marker. One can work by hand from the markers alone (drag pentagons, slice) and never
  quantize.
- **UI**: board 6 of the mockup (Markers first, then Quantize). No new component: the pentagon is board 3's, the band
  and the threshold board 5's; the band's caption reads "Markers".
- **Audio**: the warp copy is rendered again only when a change ends (threshold released, a marker added, removed
  or moved), never during a drag; the waveform redraws through the new map at once while the previous copy plays.
- Approved by the composer (spec and board 6), 2026-11-16. Implementation notes: a stored marker has a kind
  (own, edge, guided); own markers pull only while their transient is active, so an inactive one stays stored and
  pulls again when it comes back. *Find markers* and *Slice at markers* are registry commands; *Add warp marker at
  playhead* became *Add audio marker at playhead* (the same point as *Add transient at playhead*). A part is no
  longer detected when the editor first shows it.
- Checked: `AudioQuantiseSession` (a second Apply starts from the original positions, one undo step each; one
  marker per transient; a raised threshold stops a marker pulling and the undo brings it back on the grid; a
  pentagon drag moves its marker only, one undo step; a marker added after Apply pulls nothing; Slice at markers
  cuts at the two markers, the pieces stay in place, one undo step; an earlier warp is adopted as hand transients
  and pulls as before); `AudioQuantiseUI` (no markers before Find markers and Quantize disabled, Find markers
  through the drawer, a marker per attack; a double-click adds a marker that stretches nothing; a lane following
  the guide shows its pentagons at the guide's markers; a pentagon drag by mouse stretches the audio; Commands
  search finds Find markers, Slice at markers and Add audio marker; Add audio marker at playhead adds a
  transient); `ctest` 39/39. Snapshots regenerated: `audio-editor.png`, `audio-editor-group.png`.
- Composer, 2026-11-16: a drawer taller than the panel scrolls (wheel, or a scroll bar at its right edge), so Apply
  stays reachable. Checked in `AudioQuantiseUI` (a 300-px drawer shows the bar and the wheel brings Apply into view).
- Composer, 2026-11-16: after Find markers and a Slice the UI crawled (the arrangement would not scroll). Measured
  (Debug, a 62 s file, 240 markers, 241 pieces): one audio part's view took 20 ms and an arrangement paint 4 s,
  because every query parsed the stored detection text that each piece carries. The parsed list is now cached per
  text buffer and the marker filter reads it only when a part has own markers; the editor's reload lists the parts
  once. Same measurement: 241 views 16 ms, arrangement paint 32 ms, refresh after the Slice 78 ms (was 1.1 s).
- Composer, 2026-11-16: `Examples/Audio.composer` (748 audio parts after the slices, 13 541 stored markers, a
  15.5 MB Project.xml) opened slowly and the arrangement scrolled in jerks. Measured on a copy (Debug, offscreen):
  a wheel step and its paint 93 ms, an arrangement paint 27–45 ms, a refresh 124 ms, the idle message thread 33 %
  busy. Causes: every track control refresh (each scroll and transport tick) asked AVFoundation for the microphone
  permission, per track; every part view recomputed its pulling markers, the warp key and a file check several
  times per paint. Now the permission answer is kept for a second, and the warp data is cached per part until the
  edit's state changes (a generation counter listening to the whole state). Same copy: a wheel step and its paint
  40 ms, an arrangement paint 13–27 ms, a refresh 42 ms, the idle thread 14 %. The open itself (about 1.4 s here)
  is mostly Melodyne's ARA factory and the XML parse.
- Not verified: the composer's hand use and listening.
