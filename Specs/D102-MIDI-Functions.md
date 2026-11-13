# D102 — MIDI functions drawer: Quantize, Humanize, Transpose, Note operator

Status: specified 2026-11-12 from the composer interview; spec and mockup approved by the composer
2026-11-12 (mockup revised after the composer's comments the same day); implemented 2026-11-13, automatic
acceptance met; live GUI check done 2026-11-13 (below); the composer's own trial and listening remain. Builds on [D46](D46-Multi-Part-Editor.md) (several parts in one editor),
[D37](D37-Note-Driven-Part-Growth.md) (part growth), [D28](D28-MIDI-Controller-Lanes.md) (controller
points), [D39](D39-Adaptive-Grid.md) (grid values and feels), [D69](D69-Scale-Pitch-Quantise.md) (the
note source rule and the scale in force) and [D47](D47-Legato.md) (an application-setting parameter).
Step input is [D103](D103-Step-Input.md) (tool row, not the drawer); strum already exists (D06.3, ⌃⌥-drag) and is out of scope.

## Goal

Finish the MIDI editing toolset with the four destructive functions a composer reaches for after
playing a part in: quantize, humanize, transpose and the note operator (split a note into repeats,
equal, accelerating or decelerating). One place, live preview, one undo step per application.

## Drawer (composer interview, 2026-11-12)

- **Placement.** A drawer at the left edge of the MIDI editor, left of the keybed (and of the parts
  column when it shows), from below the tool row to the bottom of the editor. The roll keeps the rest
  of the width. Width 232 (fixed).
- **Collapse** (mockup review, 2026-11-12: no tool-row button). A chevron in the drawer's title row
  folds the whole drawer to a 24-pixel rail by the keybed, holding the expand chevron and a vertical
  "MIDI FUNCTIONS" caption; the rail's chevron (or a click on the rail) opens it again. Command *MIDI
  functions* (Piano Roll) toggles it with an assignable key; the chevrons' tooltips carry its live
  binding. Open or collapsed is an application setting.
- **Sections as an accordion.** Quantize, Humanize, Transpose, Note operator, top to bottom, each with
  a ▾/▸ header; any number may be open; open/closed is an application setting. Step input is not a
  modifying function and lives in the tool row (D103).
- **Controls** (mockup review): choices are raised buttons side by side, the chosen one peacock — never
  the recessed segmented well. A feel is two glyph toggles, **triplet** (a bracket over "3") and
  **dotted** (a note with its dot), 24 wide, tooltips "Triplet" / "Dotted" with live bindings where a
  command exists; at most one lit (peacock); neither lit means straight. The glyphs are new kit icons
  (`Icon::triplet`, `Icon::dotted`).
  The drawer scrolls vertically when the open sections exceed its height.
- **Target readout.** At the top: what the functions act on — "5 notes · 2 parts", "All notes of 3
  parts" — or "Nothing to process" in `secondary`.
- **Scope (D69 rule).** The selected notes of the open piano roll; else every note of the selected
  MIDI parts. The functions also run from the arrangement on selected parts through their commands.
- **Parameters** are application settings: the same in every project, kept across restarts.

## Live preview and Apply

- Changing a parameter of a section while there is a target starts a **preview** on that section:
  the target is recomputed from the notes as they were when the preview began (never cumulatively),
  so playback and the roll show the result at once.
- While a preview is pending the section shows **Apply** (peacock) and **Cancel**; every other
  section's Apply is disabled. **Apply** (or ↩ in the drawer) commits one undo step named after the
  function (*Quantize*, *Humanize*, *Transpose*, *Note operator*). **Cancel** or **Esc** restores the
  original notes with no history **and puts that section's values back** as they were when the
  preview began (Random's seed and the Legato overlap included; composer, 2026-11-13: "cancel riporta
  solo le note … i valori degli slider rimangono").
- A preview is **cancelled** (originals and the section's values restored, no history) when: the
  target changes (selection, active part, part set), the editor closes or the drawer collapses, a
  document is opened or closed, recording starts, another section starts its own preview, or any other
  command or note edit runs. After **Apply** the values stay as set, so Apply-again is one click.
- With no pending preview, **Apply** runs the function with the current parameters (also the
  command and its keystroke), one undo step. Applying again works on the current result.
- Implementation rule: the preview is a single open transaction; each recompute first undoes the
  current transaction only, then writes the new result. No other history entry may interleave.

## Quantize

- **Grid**: a value menu "Snap (1/16)" · 1/1 … 1/64, plus the Triplet and Dotted toggles (the D39
  values and feels). "Snap" follows the tool row grid; Free/Auto snap resolve to the
  value the roll draws.
- **Strength** 0–100 % (default 100): a note moves that share of the distance to its grid line.
- **Swing** 0–100 % (default 0): every second grid line moves later; 100 % puts it at the triplet
  position (2/3 of the pair).
- **Window** (catch) 0–100 % of half a grid step (default 100 = every note): notes farther than that
  from their nearest grid line are left alone. **Dead zone** 0–100 % (default 0): notes already closer
  than that are left alone. Dead zone ≥ window leaves everything untouched (status message).
- **Length**: Keep (default; the end follows the start) · Quantize end (the end moves to its nearest
  grid line with the same strength; an end that would fall on or before the start goes to the first
  grid line after it) · Fixed (a value menu, 1/1 … 1/64 with their triplet and dotted values; every note gets that length).
- Each note is independent (a chord's notes go to the same line when they are near it). A start that
  would fall before its part start clamps to it; a part grows when an end passes its end (D37).
  Controllers are not moved.

## Humanize

- Three rows, each with a checkbox and an amount: **Timing** ± 0–100 ms (default 10), **Velocity**
  ± 0–64 (default 8), **Controllers** ± 0–64 (default 4).
- Offsets are uniform random in ±amount. Each preview draws one random number per note (and per
  point) and keeps it, so moving an amount scales the same offsets smoothly; a **Random** button
  (dice glyph) draws new ones.
- **Keep chords together** (default on): notes sharing a start get the same timing offset.
- Timing moves the whole note (length kept), converted at the tempo where the note sits; it never
  moves a note before its part start. Velocity clamps to 1–127.
- **Controllers** offset the values of every 7-bit controller lane point (CC, channel pressure) of the
  target parts; with a note selection only the points between the first selected start and the last
  selected end. Pitch bend is never humanized. Values clamp to 0–127; point times are not moved.

## Transpose

- **Semitones** −48…+48 and **Octaves** −4…+4 (added), and a mode **Chromatic · In scale**.
- **In scale**: semitones are read as scale degrees of the scale in force at each note
  (`ProjectSession::scaleAt`); an out-of-scale note is first taken to its nearest degree (D69 rule,
  ties downward); octaves add 12 semitones.
- If any note would leave 0–127 the whole application is refused ("Transpose would move notes
  outside 0–127."); a preview then keeps the originals and shows the message.
- Step commands, no default keys (the roll's ↑/↓ and ⇧↑/⇧↓ stay as they are): *Transpose up a
  semitone*, *down a semitone*, *up an octave*, *down an octave*, *up a scale degree*, *down a scale
  degree*. Each is one undo step on the scope, in the roll and on selected parts in the arrangement.

## Note operator

- **Split by**: Count (2–64, default 4) · Grid (a value with the Triplet and Dotted toggles; cuts
  every grid step measured from each note's start).
- **Curve** −100…+100 (default 0), Count mode only: 0 equal parts; positive accelerates (each
  repeat shorter than the last), negative decelerates. The slots form a geometric series whose last
  slot is `2^(−curve/25)` times the first (±100 → 1/16 or 16×), whatever the count; they fill the
  note exactly. A strip under Curve draws the repeats (onset, gate, velocity) of the current values.
- **Gate** 1–100 % (default 100): each repeat's length as a share of its slot (minimum one tick).
- **Velocity** start 1–200 % and end 1–200 % of the note's velocity (default 100 → 100), linear across
  the repeats, clamped to 1–127.
- Each repeat keeps the pitch and the per-note data of its source; the source note is replaced; the
  repeats become the selection. Slots shorter than one tick reduce the count; a note shorter than two
  ticks is left alone.

## Strum (addition, composer 2026-11-13)

A fifth section, after Note operator, for the strum that until now existed only as the ⌃⌥-drag gesture
(D06.3, unchanged). Mockup: board 4 of the D102 canvas.

- **Direction**: Up · Down (raised buttons; Up = low to high, the gesture's right drag; Down = high to
  low).
- **Per note** 0–200 ms (default 30): the offset between successive notes, converted to beats at the
  tempo where each chord starts.
- **Chords** are the scope's notes sharing a start (within a part, two or more); other notes are left
  alone. With no chord: "No chord to strum."
- As the gesture (`chord::strumStarts`): the lowest (Up) or highest (Down) note keeps the start, each
  next note starts one offset later; **ends stay**, so later notes shorten, never below one tick.
  Strumming an already strummed chord does not regroup it (its notes no longer share a start).
- Live preview, Apply and Cancel as the other sections; one undo step named *Strum*. Command *Strum*
  (Piano Roll, no default key); also in the note and part menus.

## Legato and sliders (composer, mockup v10 comments, approved 2026-11-13)

- **Legato** ([D47](D47-Legato.md)) leaves the tool row (the Legato button, "Overlap (tick)" and its
  field are gone) and becomes the sixth section, after Strum: an **Overlap** slider 0–960 ticks and
  Apply, with the live preview, Cancel and Escape of the other sections. The overlap stays the D47
  application setting (also in Settings › Editing). The *Legato* command keeps its ID and binding and
  now runs the drawer function: on the selected notes as before (D47), or on whole parts while a Legato
  preview of them is pending. The rule (`midifn::legato`) is unchanged: next attack of the part plus
  the overlap, never past the next same pitch, last attack kept.
- **Sliders, not − + steppers**: every numeric value of the drawer is a compact value slider
  (`style::makeValueSlider`): the recessed field groove, a peacock fill from the minimum (from zero for
  the bipolar Semitones/Degrees, Octaves and Curve), a 12-pixel satin cap and the value with its unit as
  plain text on the right. Drag sets it, ⇧-drag moves it finely, a double-click on the travel returns
  to the default, a double-click on the value types it (composer, 2026-11-13), the wheel steps it.

## Scale quantize (addition, composer 2026-11-13)

Mockup: https://claude.ai/artifact/5BCECRPQKTsLA6D4ZeugKa, board 5 (approved 2026-11-13 with board 6's
option C for the rows).
- The seventh section, shown after Transpose: **Move to** Nearest · Up · Down (raised choices) and the
  readout "N of M notes outside the scale" for the drawer's target (computed only while the section is
  open). It is [D69](D69-Scale-Pitch-Quantise.md) in the drawer: each note follows the scale in force at
  its start; Nearest breaks ties downward as D69; Up and Down take the next scale pitch that way, the
  nearest in-range degree past 0 or 127. Only pitch changes.
- Live preview, Apply and Cancel as the other sections; one undo step named *Quantise pitch to scale*.
  Its command is D69's *Quantise pitch to scale* (ID and binding kept; part menu and note menu as
  before): it applies a pending Scale preview, else runs with the drawer's direction. Refused with
  "Every note is already in the scale.".
- Persistence: `pDir` in the drawer settings; the section's open flag is the seventh entry of `open`
  (the enum value is appended, so older settings keep their sections).

## Commands

Through the registry, Actions list, Commands search, user-assignable keystrokes (no defaults), live
bindings in tooltips and menus (D17): *MIDI functions* (toggle), *Quantize*, *Humanize*, *Transpose*
(the drawer's values), *Note operator*, the six transpose steps. Category Piano Roll. Function
commands are enabled when there is a scope and not while recording. *Quantize*, *Humanize*,
*Transpose* and *Note operator* also appear in the note context menu (D69) and in the part menu.

## Refusals (status message, no history)

No scope; while recording; a function that changes nothing ("Nothing to quantize.", "Dead zone and
window leave every note alone."); transpose out of range.

## Invariants

- Tracktion model and undo; each function is a pure function in `Source/MidiFunctions.h`
  (`composer::midifn`) over plain note/point values, unit-tested apart from the session; the session
  applies the result under one transaction.
- No audio-thread work; no schema change (settings are application properties).
- The preview never leaves a half transaction: cancel, Apply and every interrupting event end it.

## UI

New drawer view `UI/Library/views/midi-functions.md`, built only from kit components: accordion
section header (new kit component if no existing one fits: `components/section-header.md`), text
button (choices and feel toggles as raised buttons), menu button, checkbox, text field; values as
fields with − + steppers as in the Write chords dialog. Mockup (Claude Design): https://claude.ai/artifact/5BCECRPQKTsLA6D4ZeugKa — board 1 the editor with
the drawer (Quantize preview), board 2 the other sections and the collapsed rail; revised after the
composer's comments of 2026-11-12 (collapse instead of a chip, Step input out, Triplet/Dotted toggles,
raised choices, "Random").

## Acceptance

Automatic: each pure function (quantize strength/swing/window/dead zone/length modes, triplet and
dotted grids; humanize ranges, chord lock, seeds, clamps, pitch bend excluded; transpose chromatic and
in scale across a scale change, range refusal; note operator count/grid/curve/gate/velocity ramp,
tiny notes) and the session layer (scope rule, one undo step, preview recompute from originals,
cancel restores without history, each interrupting event cancels, part growth). Commands registered.
GUI check of the drawer and listening are recorded separately.

## Implementation

- Pure functions `Source/MidiFunctions.h` (`composer::midifn`): `quantize` (swung nearest line per bar,
  window, dead zone, Keep · End · Fixed), `humanize` / `humanizePoints` with seeded `randoms`,
  `transpose` (chromatic, `byDegrees` in scale), `split` / `slots` (geometric curve, grid, gate, ramp).
- Session `Source/ProjectSessionMidiFunctions.cpp`: `runMidiFunction` (one named step),
  `previewMidiFunction` (an `Edit::UndoTransactionInhibitor` holds one transaction; each recompute is
  `undoCurrentTransactionOnly` + rewrite, which also restores the redo history), `applyMidiPreview`,
  `cancelMidiPreview` (never undoes when another edit took over the history), settings as an
  application property. Recording and a document change end the preview.
- Drawer `Source/MidiFunctionsDrawer.h/.cpp`; kit `style::GlyphToggle`, `Icon::triplet`, `Icon::dotted`.
- `MainComponent`: layout, scope and readout, `Commands::onBeforePerform` and a press watcher ending the
  preview, roll keys ending it (`PianoRoll::onUserKey`), eleven commands, the note menu and the part menu.

## Differences from the mockup (resolved)

- The velocity ramp is two stepper rows; Swing, Window and Dead zone are steppers (see
  `UI/Library/views/midi-functions.md`). The real-component renders are
  `UI/Library/snapshots/midi-functions.png`, `midi-functions-sections.png`, `midi-functions-collapsed.png`.
- Spelling: the new commands say "Quantize" as approved; the older D69 command says "Quantise pitch to
  scale". Left as is, to be unified on request.

## Evidence (2026-11-13)

- `cmake --build build-tracktion-matched -j8`; `ctest` 15/15 in `build-tracktion-matched`, 1/1 in
  `build-style-kit` (glyph toggle and the two glyphs).
- `MidiFunctions` (pure): strength, triplet and dotted grids, full swing, window, dead zone, end and
  fixed lengths, the collapsed end, bar restarts in 3/4, the part floor; humanize seeds, chord lock,
  clamps, zero amounts, points in range; transpose chromatic, range refusal, degrees per scale, octaves;
  note operator equal, ±curve ratios, gate, velocity ramp and clamp, triplet grid, tiny notes, tick limit.
- `MidiFunctionsSession` (`session`, `ui`): one named step; refusals; preview recomputed from originals;
  cancel with no history and the redo kept; apply; a failing recompute keeping the originals; a function
  switch; a foreign edit never undone; transpose across a scale change; repeats produced and undone; part
  growth; humanize preview stable per seed, chord together, velocity range, CC limited to the
  selection's range, pitch bend untouched; settings JSON round trip and clamping; the eleven registry
  entries; the drawer layout and readout; a drawer change previewing; another command, a press outside
  cancelling and a press inside keeping it; Apply as one step; direct commands; transpose steps;
  collapse and expand with the setting kept. Part-menu check updated with the four entries.

GUI check in the running Debug app (2026-11-13, a new empty session, mouse and keys): the drawer at the
editor's left edge with its target readout ("Nothing to process", "1 note · 1 part", "3 notes · 1 part",
"All notes of 1 part"); a Strength step started a Quantize preview (PREVIEW badge, Apply lit, Cancel
shown, status "Quantize preview: 2 changes"); Cancel restored the notes; Apply committed ("Quantize
applied."); Note operator Count 6 / Curve +5 / Gate 98 % recomputed live from the originals (6 repeats
per note, the selection following the repeats) and applied; Transpose +2 previewed on all notes of the
part and Escape cancelled it ("Preview cancelled."); the collapse chevron folded the drawer to the
MIDI FUNCTIONS rail and the rail's chevron opened it again. Found and fixed: a section header's chevron
kept its old state after a click until the next refresh (`Body::toggle` now refreshes; checked in
`MidiFunctionChecks::ui`). Startup took about two minutes because the saved Audient EVO16 was absent and
ARC X loaded in Monitor FX — unrelated to this task.

Humanize in the running app (same session): Random started a preview ("Humanize preview: 18 changes",
velocity stems varying, the repeats' timing spread), Velocity ± 16 widened it from the same offsets, and
Apply committed it. The ⌃⌥-drag strum gesture (D06.3) could not be driven live: the automation tool does not carry ⌃⌥
through a drag into the window; its automatic checks stand. The drawer's Strum section (addition,
approved 2026-11-13): `midifn::strum` over `chord::strumStarts`, checked in `MidiFunctionsTests`
(`strumChecks`: up, down, ends kept, lone notes, chords per part, zero ms, the one-tick floor) and in
`MidiFunctionChecks::session` (30 ms at 120 bpm, one *Strum* step, "No chord to strum."); registry and
part-menu checks include it (CommandChecks count 433).

Strum section in the running app (new build, 2026-11-13): on a three-note chord, Per note 150 ms
previewed an up-strum low to high with the ends kept ("Strum preview: 2 changes"); Down re-ordered it
high to low from the originals; Apply committed it ("Strum applied."). The section chevrons now follow
their clicks (the fix above, seen live).

Not claimed: listening, Release and Windows.

Evidence (2026-11-13, Scale quantize and Cancel restore): `cmake --build build-tracktion-matched -j8`
and `build-style-kit` build; `ctest` 15/15 and 1/1 passed. `Chords` covers Up and Down and the 0/127
edges; `MidiFunctionsSession` covers the Scale quantize preview, Cancel, the *Quantise pitch to scale*
step and its refusal, the section and its readout, and Cancel (button, another command, a press
elsewhere) restoring Strength in the drawer and in the saved setting. Snapshots regenerated
(`midi-functions-sections.png`, `piano-roll-harmony.png`). Not checked in the running app.
