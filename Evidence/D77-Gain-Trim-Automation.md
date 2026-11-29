# D77 — Gain-trim automation with live waveform resizing · evidence

[Specification](../Specs/D77-Gain-Trim-Automation.md)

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
