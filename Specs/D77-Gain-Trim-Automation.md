# D77 — Gain-trim automation with live waveform resizing

Status: CLOSED 2026-11-19 — automated render, UI and full ctest checks pass; composer acceptance after the hand checks
and listening: "Ascolto ok, chiudi D77". Spec approved 2026-11-19 ("Approvo, fai il mockup"), including the three open points with their
recommendations. Mockup (Claude Design, approved 2026-11-19, "Approvo tutto"): https://claude.ai/artifact/N8Nar147QgKg46vieC4Hup —
board 1 gain lines on the arrangement (curve, flat part-gain line, fade, MIDI part without a line, the tool-row
Gain lines toggle), board 2 gestures (point drag, flat-line part gain, +24 dB clamp, split, reverse, missing media),
board 3 the Part Gain call-out, part and View menus and Commands search, board 4 the audio editor lanes.
The board's additions are part of the approval: a **Gain lines** glyph toggle in the arrangement tool row (the
Show Gain Lines command, lit `accent` while on), and the Part Gain call-out applies live with no buttons.
Builds on [D72](D72-Strip-Silence-Normalise-Reverse.md) (part gain, the name-row gain badge, Reset Part Gain),
[D61](D61-Automation-Lanes.md) (point, bend, segment, marquee and Shape editing), [D70](D70-Fades-And-Crossfades.md)
(fades), [D71](D71-Part-Edge-Time-Stretch.md) (stretch), [D76](D76-Audio-Takes.md) (take hosts and comp segments),
[D05](D05-Audio-Editing.md) (audio parts, the waveform, the audio editor) and [D17](D17-Commands-And-Keybindings.md)
(commands).

## Interview (2026-11-19)

- **Where the curve lives**: on the audio part (clip gain, Pro Tools/Cubase model). It moves, copies, splits and
  deletes with the part, adds to the part gain (D72 Normalise) and plays before the track fader. No track lane.
- **Where it is edited**: a gain line drawn over the waveform, shown by a toggle, editable in the arrangement and
  in the audio editor. The waveform resizes live while a point or segment is dragged.
- **Manual part gain** (deferred by D72): a value slider in a part call-out, and a vertical drag of the line while
  the part has no points. The D72 badge stays.
- **Range and editing**: −∞ … +24 dB; D61 editing (points, bends, segment drag, marquee, Shape tool, Alt bypasses
  snap) on a dB scale.
- **Fades**: stay D70 objects with their handles; the curve is a separate stage and the two multiply.
- **Stretch and reverse**: points are anchored to the audio material, so they stretch with D71 and mirror with
  Reverse — a lowered syllable stays lowered.
- **Takes**: one curve on the comp host part, over the comp; switching takes leaves it unchanged.
- **Acceptance**: automated render checks, listening, a real-component snapshot against the mockup, and
  save/reopen with undo/redo.

## Goal

Ride the level inside an audio part — tame a loud breath, lift a soft phrase of a solo, duck a temp-track hit under
dialogue — where the audio is, seeing the waveform change as the level is drawn, without a mixer lane that ignores
the part when it moves.

## Behaviour

### The gain line

- **Show Gain Lines** (view toggle, arrangement-wide, remembered with the project's view state) draws one line over
  every audio part: the total level the part plays at, part gain plus curve, on a dB scale over the part height
  (0 dB at about 70 % of the height, +24 dB at the top, −∞ at the bottom; exact law in the mockup). The audio
  editor always shows the line of its part.
- A part with no points shows a flat line at its part gain. Points draw as D61 points (hollow when unselected,
  oxblood when selected), bends as hollow mid-segment circles.
- The line and its points are hit-tested before the part body only while Show Gain Lines is on (arrangement) or
  always (audio editor); elsewhere on the part, part gestures work as before.
- **Live waveform**: the waveform draws scaled by the curve at every pixel (and by the part gain, as D72), and
  follows a drag every frame. Fades still draw as D70 draws them, on top.

### Editing

- Editing is D61's on the line, on a dB scale: click with Draw adds a point, drag moves points (Alt bypasses snap,
  ⇧ constrains to one axis), bend handles, drag a segment vertically to move both ends, marquee selection, cut,
  copy, paste, duplicate and delete of points, Paint and Erase, the Shape tool, double-click a point to type its
  level (dB) and position. A gesture is one undo step: *Edit gain curve*.
- **Part gain**: with no points, dragging the flat line vertically changes the part gain (one undo step, *Change
  part gain*), the D72 badge updating live. With points, a segment drag moves its points (D61); the part gain is
  then changed in the call-out.
- **Part Gain…** opens a call-out anchored to the part with a value slider (−100 … +24 dB, the D72 clamp; drag,
  ⇧-drag fine, double-click the value to type it, double-click the travel to reset to 0 dB). It applies to every
  selected audio part, relative when they differ (the slider shows the first part's value and moves all by the same
  amount). One undo step on release.
- **Reset Gain Curve** removes every point of each selected audio part, one undo step. D72's Reset Part Gain is
  unchanged (it resets the part gain only).
- The curve range is −∞ … +24 dB relative to the part gain; the total is clamped to +24 dB (the line stops at the
  top and the readout says so).

### Carried with the part

- Points are stored on the audio material's own time (the source file's seconds), so:
  - Move, copy, paste and duplicate carry them unchanged.
  - **Trim** hides points outside the visible region and reveals them again when trimmed back; the level at a trim
    edge is the curve's value there.
  - **Split** gives each piece its points; the curve's value at the cut is kept as a point on both sides.
  - **Stretch** (D71) maps them with the part's warp, so they stay on the same audio.
  - **Reverse** (D72) mirrors them inside the region.
  - **Strip silence** (D72) pieces keep the points of their range.
- **Takes** (D76): the curve belongs to the take host; every comp segment plays its slice of it. Changing the comp,
  slip or take does not change the curve. New take on parts with curves keeps the host's (the first part's) curve.
- **Fades** multiply with the curve; a crossfade's two sides each play their own part's curve.
- **ARA** (D87) parts: the curve applies after the ARA plugin's output, like the part gain.

### Availability

- Editing needs an online (not missing) audio part and no recording on its track. Editing works during playback;
  the change is heard immediately (no proxy render). Missing parts show their line greyed and refuse edits.
- MIDI parts never show a gain line.

### Commands

Registered in the shared registry (category Arrangement), listed in Actions and Commands search, user-assignable
keystrokes, live bindings in menus and tooltips: **Show Gain Lines** (toggle, no default binding), **Part Gain…**,
**Reset Gain Curve**. The audio part menu lists Part Gain… and Reset Gain Curve after Reset Part Gain; the
arrangement's View menu lists Show Gain Lines.

## Architecture

- **Model** (pure, testable): `GainCurve` — points `{sourceSeconds, dB, bend}` plus the mapping to the part's
  timeline seconds through its offset, warp map (D71) and reverse flag, the value at a time, and the split and
  slice operations. Stored on the part's Tracktion clip state as a child tree, so undo, copy and save are
  Tracktion's.
- **Playback**: the curve is realised as a sample-accurate gain stage in the clip's own plugin list (rendered from
  the model whenever the curve, trims, warp or reverse change, on the message thread). Tracktion's VolumeAndPan
  stops at +6 dB, so the implementation either moves the curve's maximum into the clip's `dbGain` and plays the
  remainder (≤ 0 dB) through VolumeAndPan's volume curve, or adds a small native gain plugin; the first step is a
  probe that measures both against a render. Comp segments receive their slice of the host's curve. Nothing
  allocates or locks on the audio thread beyond Tracktion's own automation reads.
- **UI**: the line and the scaled waveform reuse the D72 gain drawing and the D61 lane drawing and hit-testing
  (moved into the kit if not yet shared); the call-out reuses D72's call-out and value slider.
- **Persistence**: a `GAINCURVE` child under the clip. A document without it opens unchanged; older builds ignore
  it (the part plays at its part gain). Belongs to the "automation and performance" schema bump if one is still
  open; otherwise no bump is needed because the child is optional.

## Acceptance

1. Render checks (`TransportTests`): a part with points renders the expected level at each point and between
   points (linear and bent), with part gain, with fades, stretched, reversed, split, trimmed, and as a comp
   (two segments); the +24 dB clamp holds; no discontinuity at points (max sample step bound).
2. Save/reopen and undo/redo round-trip every case of 1.
3. Commands appear in Actions and Commands search with assignable keystrokes and live menu bindings.
4. A real-component snapshot of the gain line, a drag in progress and the call-out compared to the approved mockup.
5. Listening (composer): drawing over a sustained cello and a vocal phrase during playback is immediate and
   click-free.

## Out of scope

Track-level trim lanes, gain curves on MIDI parts, a gain curve per take, destructive gain, recording the curve
from a fader in real time (D62 modes), clip-gain-to-track-automation conversion.

## Open points (recommendations)

1. **Show Gain Lines default**: off in the arrangement (the parts stay clean), always on in the audio editor.
   Recommended.
2. **dB scale of the line**: the mixer fader law (0 dB near 70 % of the height), so the line reads like the fader.
   Recommended.
3. **Relative Part Gain… on a mixed selection**: moves every part by the same amount (keeps relative levels).
   Recommended; the alternative sets them all to one value.

## Implementation — 2026-11-19

- `Source/GainCurve.h/.cpp` (pure): points `{time, db, bend}` anchored to the original file's seconds (content
  seconds for a part with takes), the gain line's scale (`positionOf`/`dbOf`: 0 dB at 0.7, +24 dB at 1, −100 dB and
  below silent), interpolation on that scale with D61's bend (`CurveSegment.h`), the `GAINCURVE`/`POINT` child of the
  clip, the part's `Mapping` (stretch, reverse, warp map) and the curve as played on the timeline (`played`).
- `Source/PartGainPlugin.h`: `composerPartGain`, a clip-plugin stage (created by the host behaviour like the other
  native stages). It holds the played curve behind one atomic pointer; replaced curves are freed two seconds later on
  the message thread; the gain is computed every 16 samples and ramped. Tracktion's clip level keeps the part gain;
  the stage plays the total minus the part gain, so +24 dB needs no headroom trick (the probe's other branch).
- `Source/ProjectSessionGainCurve.cpp`: queries and edits (one undo step each), the D61 lane bridge in part-local
  beats (`gainLaneKey`) or seconds (`gainLaneSecondsKey`, the audio editor), the part gain gesture
  (`changeAudioPartGains`, one transaction per drag), `syncGainStages` (a 20 Hz follower on the edit generation),
  `renewCopiedGainStages` (Tracktion's split and copies keep a clip plugin's item ID: each copy's stage gets a new one
  inside the edit's undo step, from `reconcileAudioTakes`), segment stages for parts with takes.
- UI: `Arrangement.cpp` (gain line painting and hit-testing, the waveform scaled per column, D61 editor reuse, the flat
  line's drag, double-click typing, the tool-row toggle, the Part Gain call-out), `AudioEditorPanel.cpp` (the lane's
  line and its gestures), `AudioProcessViews.h` (`PartGainView`), `MainCommands.cpp`/`Commands.h` (Show Gain Lines,
  Part Gain…, Reset Gain Curve; unbound), `MainComponent.cpp` (View menu, ticked), view state
  `composerShowGainLines`. `UI/Library` updated: arrangement, audio editor, callout, tool row; snapshots
  `gain-lines.png`, `gain-drag.png`, `part-gain-callout.png`, `gain-editor.png`.
- No schema bump: the child and the stage are optional; a document without them opens unchanged.

Resolved differences from the approved text and boards:

- **ARA parts take no curve** (the spec said the curve plays after the ARA output): Tracktion builds an ARA part's
  node past the clip's plugin list, so the stage would not be heard. Editing is refused with "Render the part's ARA
  edits to audio before drawing its gain."
- **Parts with takes** have a curve but no part gain (D76 already refuses part gain on them); Part Gain… skips them.
- **Split** keeps the whole curve on both pieces instead of adding a point at the cut: the level at the cut is the
  same on both sides by construction. Stretch, reverse, trim and strip silence never rewrite points (anchored to the
  file), which is what "points follow the audio" asked for.
- **Tool row**: the Show Gain Lines toggle is a new kit glyph, `gainLine`, right after Paint (composer, 2026-11-19,
  second round: "ripristina l'iconcina … subito dopo quella del paint"; the first round's labelled chip is gone).
- **Audio editor**: the line follows Show Gain Lines (feedback 2026-11-19: not always visible); its toggle is a
  "Gain lines" button at the foot of each lane's label column, aligned with Guide (second round); it has no tool row, so Cmd-click adds a point, Alt-click removes one, Select on empty waveform drags a marquee;
  Paint and Shape are arrangement-only there; double-click keeps adding a D73 marker.
- Readouts give the position in bars only.

## Evidence — 2026-11-19

- `TransportTests --gain-curve` (ctest `GainCurvePlayback`): the scale, interpolation, clamp, mapping and persistence
  model; renders of a tone with a curve — the level at and between points, with part gain +6 dB, the +24 dB clamp,
  undo/redo, stretched 200 % (the dip moved with its audio), reversed (mirrored), split (both pieces), trimmed (the
  hidden point kept), the lane round-trip, save and reopen, Reset Gain Curve; no sample step larger than twice the
  plain tone's. PASS.
- `TransportTests --audio-takes`: a −6 dB curve on a part with takes renders on both comp segments (take 2 and
  take 1), one undo step. PASS (its three `Plugin.cpp:527` debug assertions are pre-existing: 84 without D77).
- `ProjectSessionTests --gain-curve-ui` (ctest `GainCurveUI`): Commands search and unbound commands, availability,
  the part menu rows and live binding, Show Gain Lines from the registry lighting the tool row, a point drawn and
  dragged with real mouse events (one undo step each), the flat line's drag raising the part gain, Part Gain… moving
  two parts by +2.5 dB in one undo step, the slider's dB text, Reset Gain Curve, Cmd-click in the audio editor. PASS.
- Full `ctest` in `build-tracktion-matched`: 46/46 pass (CommandChecks count 496 → 499, the D05 part menu list adds
  the two rows).
- Real-component snapshots compared with boards 1–4: lines, points, bend handle, dashed 0 dB, scaled waveforms, the
  drag readout with the dashed line before the drag, the call-out, the audio editor lane.
- A debug-only Tracktion assertion (`tracktion_EditItem.h:132`, duplicate item ID) fires on a split of a part with a
  stage before its ID is renewed in the same step; release builds are unaffected.

Feedback 2026-11-19 (composer, first hand check): (1) "manca undo sul gain della parte nell'editor" — not reproduced
by the checks (the editor's flat-line drag is undone by the registry's Undo); the exact steps were asked for. (2) The
editor's line is now behind Show Gain Lines, with a header chip; several points can be selected (marquee in the editor,
Shift/Cmd-click on both surfaces) and deleted — Delete of gain points went through the lanes' batch path, which did
not know the gain curve and failed silently: fixed in `setAutomationEdits`. (3) The tool-row toggle is now a labelled
chip and turning it on states the gestures in the status row. `--gain-curve-ui` covers marquee + Delete, Shift-click
+ registry Delete, the editor toggle and Undo of the editor's part gain.

Feedback 2026-11-19, second round: "mi fa fare solo un undo" — not reproduced: `--gain-curve-ui` makes three drags
in the arrangement and three in the audio editor, then three Cmd+Z each through the focused component, and every step
returns (the history lists each "Edit gain curve"). Driving the app in the background could not deliver drags to the
timeline. Undo and Redo now name the step in the status row ("Undo · Edit gain curve"), and an undo from the audio
editor keeps the keyboard focus there (it went to the arrangement timeline).

Feedback 2026-11-19, third round ("funziona tutto"): the two toggles are independent — the arrangement's glyph shows
the arrangement's lines only, the editor's lane button the editor's only (a fourth registry command, Show Gain Lines in
Audio Editor, view state `composerShowEditorGainLines`). `--gain-curve-ui` checks that each leaves the other alone.

Acceptance 5 and the hand checks: the composer tried the gestures in the app and listened ("funziona tutto",
"Ascolto ok, chiudi D77", 2026-11-19).

Follow-up for D80: an offline render must call `ProjectSession::syncGainStages()` before it builds its graph.
