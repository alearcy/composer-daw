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

## Unused warped copies — 2026-11-17

Every save, once the document is written, deletes from its Audio/ folder the files named like a warped copy
("<stem> warp <hex key>.wav", or a render's hidden ".….rendering" left by a crash) that the saved edit does not
name, that no part expects and that no render in flight writes (`removeUnusedWarpCopies`). Originals, recordings
and other media are never touched; Save As cleans the new package only, so the earlier document keeps what it
names. A copy undo or redo names again is rendered again, as on reopen, while the copy playing now (or the
original) keeps playing. Checked in `AudioQuantiseSession` (a planted stale copy and a crash leftover go, the
playing copy, the original and an imported "Time warp take.wav" stay, a render in flight keeps its hidden file);
`ctest` 39/39.

## Later decisions

Decisions taken during feedback. Where they differ from the text above, they win.

- No silence after a warp edit: the previous copy (or the original) plays until the new one exists, and only the changed range is rendered. The arrangement draws warped parts from the original through the map (replaces "plays silent with the preparing bar").
- A press or drag on the editor's rulers moves the playhead. Editing transients during a preview recomputes the preview.
- A double-click on one of several selected parts keeps the selection, with that part active. Lanes scroll vertically past the panel height.
- Guides are a per-part toggle (saved, undoable); they replace the guide menu and the double-click choice.
- Threshold (dB, −30 default, −60..0, lane lines and drawer slider) replaces Sensitivity.
- Markers and transients are one kind of point. Markers are found only on request (*Find markers*); the threshold and hand edits change them at once; Apply Warp always starts from the original positions; Slice at markers cuts without moving.
- The drawer has two sections, Markers then Quantize, and scrolls when taller than the panel (board 6).

## Evidence

[History and evidence](../Evidence/D73-Audio-Quantise.md).
