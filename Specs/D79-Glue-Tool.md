# D79 — Glue tool: MIDI to MIDI, audio to bounce, hybrid to audio

Status: CLOSED 2026-11-19. Automated checks pass (see Evidence); the composer ran the GUI and listening checks
(TEST_GUI.md, Colla), including the glue under a transposition ("OK il glue funziona perfettamente"; "Ascoltato, chiudi D79"). Spec approved 2026-11-19 ("Approvo, fai il mockup"), including the three open points with their
recommendations. Mockup (Claude Design, approved 2026-11-19, "Approvo, ma il glifo del tool lo vorrei più simile
a quello di logic"; the glyph was redrawn as a glue tube tilted 45°, nozzle down-left with one drop, pointer
hotspot on the drop): https://claude.ai/artifact/RsZTGfnWfnPs2H6nKv9uKE —
board 1 the Glue stroke across MIDI, audio, hybrid and single-part tracks (spans and outcome chips), board 2 the
result after release, the hybrid question (two wordings) and the render status row, board 3 the glyph, part and
Edit menus, Commands search and the refusal lines. The board's two question wordings are both kept: the first
for a single hybrid track, the second (one line per track) when a gesture renders more than one track.
Builds on [D92](D92-Scissors.md) (the stroke tool it mirrors), [D66](D66-MIDI-Takes.md) (MIDI join keeps takes),
[D76](D76-Audio-Takes.md) (audio take hosts), [D70](D70-Fades-And-Crossfades.md), [D71](D71-Part-Edge-Time-Stretch.md),
[D72](D72-Strip-Silence-Normalise-Reverse.md), [D73](D73-Audio-Quantise.md), [D75](D75-Audio-Stretch-Algorithms.md),
[D77](D77-Gain-Trim-Automation.md) (what an audio part sounds like), [D59](D59-FX-Composer.md) (the instrument
in the Plugin slot) and [D17](D17-Commands-And-Keybindings.md) (commands).

## Interview (2026-11-19)

- Gesture: a pointer tool **and** a command. The tool works by dragging through parts (D92 stroke style).
- Audio to audio: one new rendered file with everything the part does before the track: part gain, gain curve,
  fades and crossfades, stretch/warp/quantise, reverse, silence in the gaps. Fader, pan, inserts and sends excluded.
- Hybrid (MIDI and audio parts together): the composer is warned that everything becomes audio; the MIDI parts
  are rendered through the track's instrument and the result is one audio part with the other audio.
- MIDI render source: the instrument (or instrument rack) only, before inserts, fader, pan and sends.
- Instrument tails past the last part are cut: the result covers exactly the glued range.
- MIDI gaps are included, overlapping notes kept as they are.
- The originals are replaced; one undo step restores them. Original audio files stay in the project's pool.

## Behaviour

### Gesture

- Sixth arrangement tool, after Scissors: **Glue** (new glyph `Icon::glue`; the pointer carries it). Arrangement
  only: the piano roll has no Glue tool (Legato, D47, joins notes).
- Press on a part and drag: every part the pointer crosses, on every track it crosses, is collected and drawn
  highlighted while dragging. Release glues, **per track**, the crossed parts of that track into one part. A track
  with fewer than two crossed parts is untouched. A click on a single part glues it to the next part on its track
  (a gesture that would glue nothing does nothing and leaves no history).
- If the pressed part belongs to the selection, the selected parts of the crossed tracks are glued too (as
  Scissors treats a selection).
- Command **Glue Parts** (default **Cmd+J**): glues the selected parts per track (tracks with fewer than two
  selected parts are skipped). Tool command **Arrangement: Glue tool** (default **J**). Both in the shared
  registry, the Actions list, Commands search, assignable, with live bindings in menus and tooltips; Glue Parts
  also appears in the part context menu and the Edit menu, greyed out when it would glue nothing.

### Per track, by the kinds of the glued parts

- **All MIDI → one MIDI part**, from the start of the first to the end of the last; gaps stay empty; every note
  and controller keeps its project time, overlaps included; notes hidden by a part's offset stay hidden (they are
  outside the new part's range only if they were outside their own). Takes kept per index and comp sections kept
  (D66). Articulation directions (D63) and region automation (D61.2) move into the glued part at their project
  time. Name, colour and routing of the first part. No render, no question.
- **All audio → one audio part on a new rendered file** covering the glued range: each part sounds exactly as it
  plays now (part gain, D77 gain curve, D70 fades and crossfades between the glued parts, D71/D73/D75 stretch and
  warp, D72 reverse); gaps are silence. The new part has neutral part gain, no gain curve, no fades, no warp, no
  reverse: it is all in the file. Fades of the first part's start and the last part's end stay audible in the file;
  a crossfade with a part **not** glued is kept as a D70 fade on the new part's edge. Name and colour of the first
  part. No question.
- **MIDI and audio → one audio part** (hybrid): a confirmation first — "Glue to audio: the MIDI parts are played
  through *<instrument>* and replaced by audio, together with the audio parts. Undo restores them." —
  **Glue to Audio** (default) / Cancel. The MIDI parts are rendered through the track's Plugin slot (instrument or
  instrument rack) alone, with the track's tempo, transposition (D78) and articulation output as heard; the audio
  parts as above; the two are summed into one file. Tails past the range end are cut. One question per gesture,
  listing the instruments when several tracks are hybrid.

### Under a transposition (D78)

- The rendered file holds the **written** pitch: the track plays as written while it renders (MIDI passes the
  transposition node unchanged, audio parts play their copies without the shift, prepared first). The glued part
  then follows the Transpose lane like every audio part, so an offset is heard once and a later change of the lane
  still reaches it. A track that already plays as written renders as it plays. Composer, 2026-11-19 ("Sì, correggi").
  Trade-off: in a hybrid glue the instrument's part is then pitch-shifted audio, no longer notes played transposed.

### Refusals (a notice, no history)

- Recording in progress; a glued audio part with missing media; an ARA part not yet rendered ("Render ARA to
  audio first", D87); a hybrid track with no instrument in its Plugin slot, or a quarantined one (D88).
- Parts on a frozen or disabled track, once D81/D83 exist.

### The rendered file

- Written to the project's Audio folder as "<first part name> Glue.wav" (unique name), 32-bit float, the project
  sample rate, stereo when any source is stereo or the instrument is, mono otherwise.
- Rendered offline on the message thread with a progress notice and Cancel; cancel or failure deletes the file and
  leaves the project untouched. The project changes only after the file exists: one undo step "Glue".
- Undo removes the new part and restores the originals; the file stays in the pool (as every recorded file does)
  until the project's unused-media cleanup removes it.

## Invariants

- Tracktion model and undo, no second model. One gesture or command = one transaction; refused or cancelled
  glues leave no history.
- MIDI glue never renders and never loses a note, controller, take, direction or automation point.
- Audio glue: the glued range renders sample-identically (within float rounding) to playing the originals with
  the track's inserts, fader and sends bypassed. Nothing runs on the audio thread beyond Tracktion's offline
  render; the live graph is not touched while rendering.

## Architecture

- **Gesture**: `Arrangement` gains the Glue tool beside Scissors and reuses its stroke collection; per-track
  grouping is a pure function of the crossed parts (testable).
- **MIDI**: `ProjectSession::joinParts` (D66, already used by take recording) becomes the single join; it is
  extended to move region automation and to keep the first part's name, colour and routing.
- **Audio and hybrid** (as specified; the implementation took the fallback, see Implementation): render in a scratch Edit, as `renderAraPart` does: copy the glued parts' clip states
  (with their clip plugin lists, so D77's PartGainPlugin plays) at their offsets into a single-track scratch Edit,
  and render with track and master plugins off. Hybrid copies the track's Plugin-slot state (plugin or rack) into
  the scratch track as its only plugin. The first implementation step is a **probe** that renders both a glued
  audio range and a hybrid range and compares them with a render of the live track with inserts bypassed; if
  copying the instrument state is not faithful (plugin state, latency, rack modulators), the fallback renders the
  live Edit's track with `allowedClips` and a temporary insert bypass, stopped transport, inside one restore scope.
- **Persistence**: none new; the result is ordinary parts and an ordinary audio file. No schema bump.

## Acceptance

Automatic (Tests): stroke grouping per track; MIDI glue keeps notes, gaps, takes, directions and region
automation and restores in one undo; audio glue of parts with gain, gain curve, fades, crossfade, stretch and
reverse renders equal (within -90 dB residual) to the originals; hybrid render of a test instrument equals the
live render with inserts bypassed; tails cut at range end; refusals leave no history; commands registered with
defaults `J` and `Cmd+J`. GUI (the stroke highlight, the hybrid question, menus) and listening are recorded
separately.

## Out of scope

- Including track inserts, fader or sends in the render (that is D82 Bounce in place and D80 Render).
- Gluing across tracks into one track; gluing in the piano roll.
- Keeping audio takes through an audio glue: a take host renders its current comp (see open point 1).

## Open points (recommendations)

1. Audio take hosts (D76) in an audio glue: **render the current comp, other takes are dropped** (undo restores
   them); alternative: refuse until the comp is flattened.
2. Hybrid with an instrument that has latency: **compensate** (the file is aligned to the timeline) — the render
   must remove the plugin's reported latency.
3. Default keys `J` / `Cmd+J`: **free today**; `G` is Grid: Auto.

## UI to design (Claude Design, before implementation)

Glue glyph and pointer, the tool-row placement, the stroke highlight of crossed parts across tracks, the hybrid
confirmation, the render progress notice, part menu and Edit menu entries. Done: see the mockup link above.

## Implementation — 2026-11-19

- **Render path (the probe's outcome)**: the live Edit's track is rendered, not a scratch Edit. Copying the Plugin
  slot into a scratch Edit would lose what the live track plays around it (the D78 transposition node, the D63
  articulation output, rack modulators, PDC through D100's audio tap), so the spec's fallback became the design:
  `ProjectSession::renderGlue` frees the playback graph (`AraGraphRelease`), switches off every plugin of the channel
  except the Plugin slot when MIDI is rendered (Tracktion's render leaves a plugin that is off out), clears mute and
  solo, sets solo-isolate, sends the track straight to the default device (a bus or folder output would leave it out
  of a one-track render) and renders with `tracksToDo` = the track and `allowedClips` = the glued parts (plus a take
  host's segments), master plugins off, 32-bit float at the device rate, mono only when every source is mono.
  Every change is written outside the undo history and restored in reverse order (`StateRestore`) before the graph
  comes back. Tracktion drops the graph's latency itself (`NodeRenderContext`), so the file is timeline aligned.
- Rebuilding the graph makes Tracktion write the plugins' own state through the Edit's undo manager; those writes go
  into a transaction of their own that is taken back after the renders (as `setUpAra` does), so a cancelled glue
  leaves no history (found as a 1-in-4 flaky test).
- `Source/ProjectSessionGlue.cpp`: `glueGroups` (per track, two or more parts, by start, the kind and the Plugin
  slot's name), `glueRefusal`, `renderGlue`, `glueParts` (every file first; then one transaction "Glue": MIDI groups
  through `joinParts`, audio and hybrid groups as one new wave clip with the first part's name and colour, the outer
  D70 crossfades carried as fades, the originals removed, `reconcileCrossfades`, the glued parts selected).
- `joinParts` (D66) now also merges region automation (`mergeRegionAutomation`, ProjectSessionAutomation.cpp).
- UI: `Icon::glue` and its cursor (kit), `Arrangement::Tool::glue` with the stroke, its span bands, outlines and chips
  (`paintGlue`), the part menu rows, `MainComponent::glueParts`/`runGlue` (refusal in the status row, the question,
  `GlueRenderBar.h` while rendering, commands suspended), the registry entries `arrangementGlue` (J) and `glueParts`
  (Cmd+J, category Arrangement as the board shows), the Edit menu rows. `UI/Library` updated: icons, tool row,
  arrangement (new Glue section), notice box; snapshots `glue-stroke.png`, `glue-question.png`, `glue-tool-row.png`.
- D78 follow-up (2026-11-19): `renderGlue` sets the track's `transpose::excludedID` outside the history, refreshes the
  transposition (the node's snapshot and the audio copies) and waits, with Cancel, until every glued audio part plays
  its unshifted copy; after the render the flag goes and the shifted copies (still on disk) play again. The property
  moved from ProjectSessionTransposition.cpp to `Transposition.h` so both files name it once.
- No schema bump.

Resolved differences from the approved text and boards:

- **Part name**: the glued audio part keeps the first part's name (the spec); the board's "… Glue" labels are the
  file's name ("<first part name> Glue.wav").
- **Edit menu** gains Split at Playhead beside Glue Parts, as board 3 draws it (it was only in Commands search).
- **A press off every part** with the Glue tool acts as Select (marquee); the board shows only presses on parts.
- **A refused group refuses the whole gesture** (one notice, nothing changes), rather than gluing the other tracks.
- The span band is painted over the parts at 12 % (the board draws it behind them); the outlines and chips match.

## Evidence — 2026-11-19

- `TransportTests --glue` (ctest `GluePlayback`): pass, 15 of 15 repeated runs after the history fix — MIDI: three
  parts with a gap, a duplicate note, region automation; every note keeps its project time, region points move to
  bars 13/15, one undo restores, a single part glues to nothing with no history. Audio: three pieces with part gains,
  fades, a gain curve and a gap, through a delaying insert and a −6 dB fader: the glued part renders to a residual of
  −194 dB against the originals (the insert and fader are not in the file); undo plays as before (< −120 dB); cancel
  leaves no file and no history; progress never goes back; a crossfade with a part outside the glue stays a fade on
  the new edge and still renders at −194 dB. Hybrid: refused without an instrument (no history); with an impulse
  instrument of 0 and 300 samples latency plus an insert and the fader, the glued part plays every impulse at the same
  sample and level.
- D78 follow-up, in `GluePlayback`: two 220 Hz pieces under +3 glue to a part that sounds 261.6 Hz (+3 once) and,
  with the track played as written, 220 Hz (the file is at written pitch); a hybrid A4 note through a sine instrument
  plus the 220 Hz tone under +3 sound +3 before and after the glue. With the fix switched off the same check measured
  312.5 Hz (+6: applied twice), so the test catches the defect.
- `ProjectSessionTests --glue-ui` (ctest `GlueUI`): pass — registry, default keys, availability, J arms the tool, the
  four-track stroke (snapshot), the refused release changes nothing, Glue Parts through the render bar, the hybrid
  question's heading and primary, Cancel, Glue to Audio.
- `ChromeAndToolsChecks` (ctest `ProjectSession`): the stroke, the click to the next part, the last part's click.
- Full `ctest` in `build-tracktion-matched`: 50/50 passed (registry count 512, Edit menu, part menus, seven tools).
  Style kit `ctest` in `build-style-kit`: 1/1 (the glue glyph stays inside its target).
- Known, not caused by D79: undoing the removal of a part with region automation meets a Tracktion assertion
  (`ValueTreeObjectList` in `tracktion_ValueTreeUtilities.h:162`); a plain Delete then Undo shows it too. The
  GluePlayback test therefore does not fail on assertions.
- Not verified: the GUI by hand, listening, a real hosted instrument and a real ARA/plug-in setup (TEST_GUI.md, Colla).
