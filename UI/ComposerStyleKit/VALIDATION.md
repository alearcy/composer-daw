# Validation

A dated log. Entries before 2026-11-11 name `UI/DESIGN.md` and the Impeccable sidecar, both retired by UI10: the UI
authority is `UI/Library/` (start at its `README.md`).

## UI10 Fix 7 soft depth — 2026-11-11

- `paintControlBody` / `controlBody` / `paintRecessedCues` (`ControlDepth::raised | recessed`):
  raised buttons, slots, combos and chips; recessed text editors, value labels, segment tracks and
  fader grooves; `controlEdge` on hover only; lit and pressed flat; disabled flat with divider.
- `StyleTests`: top light and under-shadow on a raised button, hover edge, recessed inner shadow and
  bottom light, flat lit state, divider groove rim. Passed.

## UI10 lighter field — 2026-11-11 (tokens 1.11.0)

- `field` #1F2F32 (1.16:1 on panel; text 11.2, secondary 6.5, danger 4.65, disabled 3.53 on it).
  Approved on the board's "Fix 5b" artboard. The edge-on-field floor is 1.5 (1.56 measured);
  a new check keeps danger and secondary at 4.5:1 on field.

## UI10 contrast pass — 2026-11-11 (tokens 1.10.0)

- `peacock` #336A64 (text on it 5.0:1), `disabled` #74847D (3.72:1 on field), new role
  `controlEdge` = `barLine` (1.8:1 on panel) drawn by `paintControlEdge` on unlit field controls.
- Selected strips and headers keep `panel` with the selection edge.
- Lit buttons without a host label colour take `foregroundFor(fill)`.
- `StyleTests`: contrast floors for peacock, disabled and the edge; an unlit button draws its edge,
  a lit one does not; a lit accent button writes a dark label. Passed.

## UI10.3 shared controls — 2026-11-11 (kit 1.5.0, tokens 1.5.0)

- `rtk cmake --build build-style-kit --parallel 8` and `rtk ctest --test-dir build-style-kit --output-on-failure`: 1/1 passed.
- New checks: an armed `TrackStateButton` lights `danger` with no oxblood tile and an untouched corner; monitoring lights the speaker `accent` with no tile; `glyphColour` states; `MuteSoloButton` fills oxblood / yellow; `PowerButton` accent while on and secondary while bypassed; a pre-fader `TapButton` lights accent and says so; `SegmentedControl` lights only the selected value in peacock and reports clicks to the host; `TextToggle` lights its text accent with no tile; the `LookAndFeel` honours a button's own text colour. The token-parity check now reads `../Library/foundations.md` (UI10.1).
- `Preview/ComposerStylePreview.png` re-rendered at 1200 × 1290 with a new row of the shared controls and inspected; copied to `../Library/snapshots/kit-gallery.png`, the row to `shared-controls.png`.
- App: `rtk cmake --build build-tracktion-matched --parallel 8` succeeded; `rtk ctest --test-dir build-tracktion-matched -j4`: 9/9 passed.

Not claimed: the running DAW was not launched for this revision; visual and gesture acceptance of the arm/monitor lamps, the status-row switch and the segments in the app remain the user's.

## Multi-selection note fill — 2026-10-28

Automatic evidence:

- Debug kit and app builds succeeded; `rtk ctest --test-dir build-style-kit --output-on-failure` passed
  1/1 and `rtk ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4.
- `paintNote` now fills both `selected` and `primary` with the oxblood selection role and keeps the
  foreground outline and the primary's two handles. The style test checks the selected fill pixel in
  addition to the existing state-distinctness assertions.
- The app's piano-roll canvas mirrors the kit: every selected note is filled with `palette::selection`;
  unselected notes and velocity keep the track colour. The rendered app checks sample both a single
  selection and a two-note selection.

Not claimed: native gestures, VoiceOver or listening.

## Note-entry ghost and two-edge handles — 2026-10-28

Automatic evidence:

- `rtk cmake --build build-style-kit --parallel 6` succeeded and `rtk ctest --test-dir build-style-kit
  --output-on-failure` passed 1/1; `rtk ctest --test-dir build-tracktion-matched --output-on-failure`
  passed 4/4.
- The kit now paints `NoteState::ghost` as a 30% track-colour fill with a faint outline, and the
  primary note carries a 3-pixel handle at each end. The style test compares ghost against normal and
  muted and keeps every note state pixel-distinct; the app-side checks sample both handle ends and the
  left/right resize cursors.
- No token or palette value changed. The Impeccable sidecar's note-state description now names the
  two-ended handle and the insertion ghost; `UI/DESIGN.md` was the matching contract (retired 2026-11-11 by UI10; the authority is now `UI/Library/`).

Not claimed: native gestures, VoiceOver or listening; the composer's GUI acceptance stays separate.

## Chrome glyphs, drawn transport bar and flat menu bar — 2026-10-27 (kit 1.4.0, tokens 1.5.0)

Automatic evidence:

- Debug kit and app builds with the paired `.dependencies/tracktion_engine/modules/juce` checkout
  succeeded; `rtk ctest --test-dir build-style-kit --output-on-failure` passed 1/1 and
  `rtk ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4.
- New kit checks: `menuBarHeight` appears in the portable tokens, the Impeccable sidecar and the
  compiled constants; rewind, loop, settings, play, stop and record each paint inside their 16-pixel
  box and leave the target corners untouched; `paintTransportBar` fills the panel role with one
  recessed edge (no gradient) and paints nothing for an empty rectangle; `drawMenuBarBackground`
  produces a flat band instead of the V4 gradient; `drawMenuBarItem` fills the open item with the
  accent; `getMenuBarFont` returns the kit body size.
- `toolCursor(Icon)` is covered from the app side (the kit test executable has no GUI initialiser):
  Select returns the platform arrow, and the pencil, brush and eraser cursors are distinct, cached
  (repeated calls compare equal) and never the arrow. Each surface keeps its stronger affordances: a
  note-handle resize cursor under Select but not under Erase, the ruler hand, and a track-edge resize
  cursor. `toolCursorImage` exposes the artwork, which was rendered and inspected: 26 pixels,
  transparent background, dark halo, legible over both the near-black canvas and a mid-light track
  colour.
- The gallery was re-rendered (`Preview/ComposerStylePreview.png`, 1200 × 1210) and inspected: the
  tool row reads Select/Draw/Paint/Erase in the app's order and a drawn transport bar shows
  back-to-start, play, stop, record and a toggled loop glyph plus the settings gear.
- App-side adoption, gestures and renders are recorded in
  [UI07](../../Specs/UI07-Workspace-Chrome.md).

Not claimed: no native gesture, VoiceOver, listening or Windows check; the gallery values and the
toggled loop glyph are illustrative.

## Piano-geometry keybed and pitch-class rows — 2026-10-28

Correction requested by the composer after using UI06, first as "i tasti bianchi non omogenei" and
then, with a REAPER screenshot as the reference, "le geometrie devono essere come quelle di un
pianoforte" plus "nell'editor le righe della griglia sono scure per i tasti neri e chiare per i tasti
bianchi". UI06's own geometry was the defect: a white key ran from the middle of the black key above
it to the middle of the black key below it, so `E` and `B` keys were 1.5 rows tall while their
neighbours were 1 row — uneven white keys. A one-key-per-row strip was tried and rejected: it is not
a piano.

The reference, measured on the supplied REAPER screenshot (12-pixel rows, 145-pixel keybed):
**seen** white keys 20–21 px tall (12 rows / 7, uniform within a pixel), seven per octave, deck
anchored so the `C` key closes on the `C` row's bottom edge; black keys 15 px tall (1.25 rows),
83/145 = 57% of the column wide, each centred on its own semitone row; row surfaces 54 (black-key
row) and 61 (white-key row) out of 143 for the white deck and 33 for the black keys, with a quiet
1-px seal at `E–F` and the louder one at `B–C`. `REAPER.app`'s strings also expose the theme model
(`piano_white_key`, `piano_black_key`, "MIDI piano key color (naturals background, sharps/flats
text)") — **seen** strings, not observed runtime drawing; the geometry above comes from the pixels.

Delivery: `keybedKeyBounds` owns the geometry (seven equal white keys per octave anchored on the `C`
row, black keys 1.25 rows tall and 57% wide centred on their row) and `paintKeybed` snaps every key
to whole pixels before filling. `paintPitchRows` now carries the pitch class: white-key rows take
`field` at 60% over the canvas, black-key rows stay on the canvas, and both places where two white
rows meet carry a seal — canvas at `E–F`, a darker one at the `B–C` octave boundary. `Source/PianoRoll.cpp` stopped painting its own rows and now calls
`paintPitchRows`, which also inverted its old tint (black-key rows were the *lighter* surface).

Automatic evidence (Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout):

- `ctest --test-dir build-style-kit --output-on-failure` passed 1/1 and `ctest --test-dir
  build-tracktion-matched --output-on-failure` passed 4/4.
- Kit checks: seven white keys per octave, each 144/7 rows tall and the full keybed width, sharing an
  edge with its neighbour; the deck anchored on the `C` row and spanning exactly one octave; black
  keys 1.25 rows tall, 57% wide and centred on their own row; the painted deck light across the column
  with one line per white-key edge and dark, narrow black keys; the sounding overload keeps key
  geometry and widths; an offset keybed honours `area.getX()`; `C` keys alone carry a name; white-key
  rows are lighter than the canvas and black-key rows are the canvas, with both white-row pairs sealed
  and the `B–C` line darker than the `E–F` one.
- App check: a rendered `PianoRoll` proves the same geometry through `keybedKeyBounds` on the live
  keybed column at 18-pixel rows, samples a black key, a white key's exposed band and the deck beside
  the black keys, and requires the grid rows to be canvas for a black key and lighter for a white key.
- Renders inspected: the native gallery (`build-style-kit/ComposerStylePreview.png`) and a rendered
  `PianoRoll` at 18-pixel rows — piano keys with equal white keys, `C5`/`C4` the only names, and
  alternating dark/light rows in the editor.

Correction after that delivery: the composer reported "la riga l'hai messa appoggiata al C#, mentre
invece deve essere a metà tra B e C". The octave seal had been drawn on the top edge of the `C` row,
which is the `C#–C` boundary; both seals now sit on the top edge of the lower row of the pair — the `E`
row for `F–E` and the `B` row for `C–B` — so the octave line is exactly where the keybed's `C` key
closes. Kit and app checks now also require the `C#–C` edge to stay a plain white-row pixel.

Not claimed: no live MIDI input, transport playback, GUI gesture, VoiceOver, listening or hardware
check; the composer's own acceptance of the running app is separate evidence. REAPER's own geometry
was measured from one screenshot at one zoom level, not from its code.

## Piano-key keybed and sounding keys — 2026-10-27 (kit 1.3.0)

Automatic evidence:

- Debug kit and app builds with the paired `.dependencies/tracktion_engine/modules/juce` checkout succeeded; `rtk ctest --test-dir build-style-kit --output-on-failure` passed 1/1 and `rtk ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4.
- New kit checks: an offset keybed honours `area.getX()` for keys, edges and deck; the white-key deck is `capLight` and the recessed black-key rows `background`; a sounding black key and a sounding white key both take the supplied colour and keep their key geometry; two white-key rows differing only by pitch class differ only by the `C` label, which proves every other row is nameless.
- New app check: a rendered `PianoRoll` paints its keybed column from the kit, sampling the white row `B4` and the recessed row `A#4` at the initial scroll position.
- The native gallery render (`build-style-kit/ComposerStylePreview.png`, 1200 × 1210) was inspected with `C5`/`C4` as the only names and two lit keys, one white and one black.

Corrections from that inspection: the first delivery drew one full-width white strip per semitone
(sequential rows, not a keyboard); the second read absolute `x = 0` instead of `area.getX()`, so an
offset keybed shifted every key left. Both are fixed and covered by checks.

Not claimed: no live MIDI input or transport playback was exercised (that needs the user's hardware and listening check), and no GUI gesture or VoiceOver check was performed.

## Workspace, identity and adoption — 2026-10-26 (kit 1.2.0)

Automatic evidence:

- `rtk cmake --build build-style-kit --parallel 4` and `rtk ctest --test-dir build-style-kit --output-on-failure` passed 1/1 with new checks for header density across the D18 presets, workspace containment/ordering from 1024×640 down to empty bounds, inspector threshold, CIELAB separation of the nine track colours (floor 18, current minimum 19.4), per-colour canvas contrast, clipping/hold meter pixels, group-rail width, range-overlay containment, folder band merging and token parity for the nine new metrics.
- The app now imports the kit: `rtk ctest --test-dir build-tracktion-matched` passed 4/4 with the dark palette adopted, including the rendered track-colour regressions and the default-colour/kit-palette equality check.
- Native renders were inspected: `Preview/ComposerStylePreview.png` (gallery, 1200 × 1210) and the app-side arrangement and roll renders produced by the project session checks.

Not claimed: GUI gestures, VoiceOver, listening or hardware; the app's window geometry still uses its own layout rather than `layoutWorkspace`.

## Piano-roll pack — 2026-10-26 (kit 1.1.0)

Automatic evidence, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout:

- `rtk cmake --build build-style-kit --parallel 4` succeeded; `rtk ctest --test-dir build-style-kit --output-on-failure` passed 1/1.
- New checks: black-key pitch classes and MIDI pitch names; top-down pitch-row mapping, out-of-range and degenerate keybeds; grid tiering (bars/beats/subdivision kept, suppressed before aliasing, invalid zoom renders bars only); lane stacking (velocity pinned to the bottom, no overlap, gutter above every lane, heights clamped to 40–240, overflow reported, empty stack, empty area); lane-header hit rectangles and compact state; controller catalogue and switch range; six note states rendered and compared pixel-by-pixel (including primary versus multi-selection); keybed black/white row pixels; grid painting drops an aliasing subdivision; empty, continuous and switch controller lanes; non-finite controller point and velocity rejection; portable token parity for the 16 new roll metrics, plus a design-contract assertion for `keybedWidth`/`minimumGridPixels`.
- `Preview/ComposerStylePreview.png` re-rendered natively at 1200 × 1210 and inspected. Three corrections came from that inspection: black keys were shortened on the wrong side, note labels were clipped at 12-pixel rows (now 14), and single-pixel grid/playhead lines were antialiased at fractional positions (now rounded). The gallery row height also changed to 16 pixels so rows fill the roll area and labels stay readable.

Not claimed: the preview window was not launched, no mouse/keyboard gesture or VoiceOver check was performed, and no controller lane exists in the running DAW. Lane membership, heights and values in the gallery are illustrative. Adding, removing, resizing and persisting lanes, reading Tracktion controller data and command wiring remain unimplemented ([D28](../../Specs/D28-MIDI-Controller-Lanes.md)); adoption of the pack in `Source/PianoRoll.cpp` is a separate task.

## Initial kit — 2026-10-26

Automatic evidence

- Debug library, native preview app and test executable built successfully with AppleClang 21 and the DAW's existing `.dependencies/tracktion_engine/modules/juce` checkout.
- `rtk ctest --test-dir build-style-kit --output-on-failure`: 1/1 passed. Checks cover fixed control columns and exact 16-pixel nesting, extreme/narrow bounds, real part-to-preview coordinate mapping and viewport clipping, invalid timing input, foreground contrast, borderless active-tool pixels, accessible tool names/tooltips, portable/native token parity, Impeccable schema-2 token parity and native PNG rendering.
- A separate CMake consumer outside the repository imported the kit with `add_subdirectory`, linked `Composer::Style`, built and executed successfully. Its check confirms the child-name inset and invariant control positions. Imported preview/test targets stayed disabled by default. macOS parent-language setup is checked explicitly and documented.
- `tokens.json`, `../DESIGN.md` and the Impeccable sidecar (both retired 2026-11-11 by UI10; `UI/Library/foundations.md` now restates the tokens) agreed with compiled palette/metrics. Native painting was rendered to `Preview/ComposerStylePreview.png`, inspected, and a meter/scale spacing issue corrected and confirmed. That first render was 1200 × 720; the current artifact is the taller 1.1.0 render above.

## Separate evidence (both deliveries)

The native preview application was built, but its window launch, mouse gestures, keyboard traversal and VoiceOver were not manually validated. The rendered component snapshot is software-rendering evidence, not an OS-window screenshot.

The full DAW is not restyled or rebuilt by this delivery. The kit installs no editing, automation, routing, plugin-hosting, telemetry, audio-thread or hardware behavior. No listening, physical hardware, real-time/PDC, Windows or light-theme acceptance is claimed. The gallery's meter/CPU/Disk values are illustrative and labelled as such. Third-party dependency binaries and sources are not included.
