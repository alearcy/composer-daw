# UI10 — Component library, kit consolidation and layout fixes

Status: approved 2026-11-11 (interview and approval the same day). UI10.1–UI10.7 implemented 2026-11-11. Done 2026-11-12: the user's final visual test of the app passed ("prova finale visiva nell'app conclusa con successo") and the library snapshots are complete.

## Goal

Turn the UI that exists today into one documented component library that any AI model (Claude,
OpenAI, DeepSeek, …) or human can read as the reference styleguide for every later feature, make the
code use those components consistently, and fix three layouts on the way: the channel strip order,
the mixer Sections menu and the track-header buttons.

## Decisions from the interview

- `UI/DESIGN.md` and `PRODUCT.md` stop being the UI authority. They bootstrapped the project; their
  still-valid content is harvested into the library, then they are removed (git keeps the history).
  The AGENTS.md rule that names `UI/DESIGN.md` as the sole design contract is rewritten to name the
  library. Impeccable stays out: it fits web projects, not this native app.
- Scope is documentation + fixes + consolidation: widgets the app builds by hand that repeat across
  surfaces move into `UI/ComposerStyleKit`, so a feature reuses them instead of re-drawing them.
- A Claude Design board of the whole library, including the three fixes, is approved before any code.

## The library

Location `UI/Library/`, plain Markdown with YAML frontmatter, no tool-specific syntax, so a model with
no access to this repository's skills can follow it from the files alone.

```
UI/Library/
  README.md          read order, authority, how to add or change a component, AI checklist
  foundations.md     colour roles, typography, spacing/metrics, depth and shadows, separation rule,
                     states (hover, down, focus, selected, disabled), contrast, cursors, motion
  components/<name>.md   one file per reusable component
  views/<name>.md        one file per composed surface (channel strip, mixer strip, track header,
                         transport bar, piano roll, arrangement, rack node, drawer, settings, menus)
  snapshots/         PNGs rendered by the kit gallery from the real components
```

`UI/ComposerStyleKit/tokens.json` stays the machine-readable token file; `foundations.md` explains
the roles and links it. The C++ in `ComposerStyle.h/.cpp` stays the rendering authority; the token
parity test now reads `tokens.json` (and the library frontmatter it quotes) instead of `DESIGN.md`.

Every component and view file uses one template:

```yaml
---
name: Knob
kind: component            # component | view
kit: composer::style::Knob # C++ symbol, or "app-local: Source/X.cpp" while not yet in the kit
status: kit                # kit | app-local | deprecated
tokens: [cap, capDark, accent, field]
used-in: [channel-strip, mixer-strip, rack-node, macro-strip]
snapshot: snapshots/knob.png
---
```

followed by fixed sections: Purpose · Anatomy · Sizes and metrics · States · Behaviour and commands
(registry, shortcuts, accessibility) · Do / Don't · Examples (C++ usage).

Per-feature decisions now scattered in `DESIGN.md` (D58 sidechain bar, D59 node grammar, D62 chips,
D63 articulation band, D66 takes chip, D90 locators, …) move into the component or view they
describe. A spec keeps the history; the library keeps the current rule.

### Initial inventory (to be confirmed during UI10.1)

Kit today: Icon/glyph set, ToolButton, LookAndFeel (text button, toggle, combo, linear fader, rotary
knob, scrollbar, tab, menu bar, popup menu), segment display, transport bar, global header, track
header painter and layout, folder header and previews, group rail, range overlay, lift and region
shadows, automation-mode chip, width knob, note (seven states), keybed, pitch rows, roll grid and
ruler, playhead, velocity lane, controller lane, lane header and lane stack, channel background,
level meter, performance readout, workspace layout.

App-local candidates to consolidate into the kit: `AutomationModeChip`, `ModChip`, `DetachButton`,
`SettingsRows`/`StartupModeChoice`, the header chips (A n, T n, macros, M/S lamps, MONO, arm,
monitor, overflow …), the insert/send slot with power, the prefixed menu button ("Name ▾"), the
segment row, the knob cell (knob + caption + value on two lines), section heading and caption, the
latency/readout label, the side drawer, the `HeaderedEditor`, node displays only where two surfaces
share them. Anything used by a single surface stays app-local and is documented as such.

## Fixes

### Channel strip follows the mixer strip

The inspector channel strip and the mixer strip become one ordered section model built from the same
kit components, so they cannot drift. Top to bottom, in signal order as on the mixer strip:
Input · Trim · Inserts · Sends · Automation mode · Pan / Width · Fader and meter · Mute / Solo
(Mono on master) · Output · Name. Track-level concerns that are not part of the signal path — Timing
(offset, chain latency, PDC wait), Monitoring and Record (arm, monitor, record mode, lanes) — gather
in one TRACK block at the top of the inspector (variant A, approved 2026-11-11); on the mixer the
Record section becomes TRACK at the top of its sections. Width is drawn with the kit fan
(`paintWidthKnob`) in both strips.
The mixer's Sections toggles keep governing which mixer sections show; the inspector shows them all.

### Mixer Sections stays open

Choosing an entry in the Sections menu toggles that section and leaves the menu open, ticks updated,
so several sections change in one visit. Escape, a click outside or the Sections button close it.
Each toggle keeps its registry command and assignable shortcut.

### Track-header buttons aligned

The kit owns the header layout (`layoutTrackHeader`, today unused by the app) and the app uses it
instead of the hand-placed coordinates in `Arrangement.cpp`. Controls sit in fixed right-aligned
columns on one baseline, identical on every row of the same height tier, so columns line up down the
whole track list. Each control has a priority; when a row is too short or too narrow, the
lowest-priority controls leave for the overflow menu as a group, never overlap and never shift
neighbours by odd amounts. Tiers follow the D18 heights (compact, normal, large); the board fixes the
exact column order and priorities for track, folder, bus, FX and master rows.

### Plugin picker opens directly (added 2026-11-11)

No menu lists plugins. A click on an empty slot — insert ("Add audio effect…"), instrument ("Choose
instrument…"), "New FX send…", a Monitor FX slot, an empty rack node — or Replace… opens the existing
`PluginPicker` call-out beside that slot at once, with no intermediate menu and no second pop-up.
The picker shows, under a focused search field and a Maker | Category segment: a "New rack" row
(always first; does what today's New rack command does), FAVOURITES, RECENT (last eight loaded), then
every installed plugin of every format (VST3, AU, CLAP once D09 lands) grouped by maker, makers
foldable. It reuses the Browser's Plugins list (D94), so favourites, folding and search match.
Typing gives one flat ranked list (favourites first), the first row selected; Return or double-click
loads into the slot as one undo step, Escape closes. The right-click menu of a slot stays short
(Replace…, Bypass, Open editor, Remove) and lists no plugins. Approved on the board ("Fix 4"),
2026-11-11. Formats (decided 2026-11-11): one row per plugin, every installed format in its caption,
the preferred first; Return, double-click and drag load the preferred format, the row's context menu
offers "Load as <other format>". One new setting, Settings › Plugins › Preferred format (AU | VST3,
AU by default on macOS), shared with the Browser.

## Delivery

One task, delivered and approved in order:

1. **UI10.1 Library** — inventory, `UI/Library/` with foundations, every component and view file,
   harvested content, AGENTS.md / `UI/README.md` rewritten, `DESIGN.md` and `PRODUCT.md` removed,
   token test re-pointed. No behaviour change.
2. **UI10.2 Board** — Claude Design board "Component library" (every component and its states) plus
   the three fixes; user approval. Linked here once approved.
3. **UI10.3 Kit consolidation** — move the approved shared widgets into the kit with tests and
   gallery entries; app surfaces switch to them with no visual change except where the board says.
4. **UI10.4 Channel strip** — shared section model for inspector and mixer strip.
5. **UI10.5 Track header** — kit header layout adopted by every row kind.
6. **UI10.6 Sections menu** — stays open while toggling.
7. **UI10.7 Plugin picker** — opens directly beside the slot; no plugin lists in menus.

## Acceptance

- `UI/Library/` contains foundations, one file per kit component and per view, each with the
  frontmatter and sections above and a snapshot rendered from the real component; no component used
  by two or more surfaces remains undocumented or app-local.
- AGENTS.md and `UI/README.md` name the library as the UI authority; no file references
  `UI/DESIGN.md` or `PRODUCT.md` as live authority.
- Kit tests pass, including token parity against `tokens.json` and layout tests for the header
  tiers and the shared strip section order; the app builds and its tests pass.
- GUI: inspector and mixer strip show the same section order; Sections stays open across several
  toggles; header controls stay aligned in columns at every height preset and narrow widths, with
  hidden controls reachable from the overflow menu. Real-component snapshots compared with the board.
- Every new or moved user action is in the registry, Actions/keyboard shortcuts and Commands search.

## Non-goals

Light theme, new features, new controls beyond what the board approves, Windows-specific chrome,
plugin editor UIs.

## Progress

- **UI10.1 done (2026-11-11).** `UI/Library/` written: README (authority, template, rules, index),
  `foundations.md`, 34 component files and 18 view files harvested from `UI/DESIGN.md`, `PRODUCT.md`,
  the kit header and the app sources. `UI/DESIGN.md` and `PRODUCT.md` removed; AGENTS.md, TASKS.md,
  `UI/README.md`, the kit README/References and D100 point to the library. The kit token test now
  checks every palette colour, track colour and metric row of `foundations.md` against the C++
  (verified failing on a deliberately wrong value). `rtk ctest --test-dir build-style-kit`: passed.
  Snapshots are `pending` until UI10.3 renders them. Historical specs keep their old links.
- Findings for the board (each component file has an "Open issue"): arm/monitor fill like lamps;
  menu button, segmented control, chip, knob cell, list row, caption and colour picker each have
  several app implementations; power, tap and slot buttons live inside `ChannelStrip`;
  `layoutTrackHeader` is unused by the app.
- **UI10.2 board drawn (2026-11-11), awaiting approval:** Claude Design canvas
  [UI10 Component Library](https://claude.ai/artifact/6RnHn2NuooPMSTYongnQqW). Eight artboards:
  Foundations; Buttons, chips and fields; Faders, knobs, meters, readouts; Menus, lists, callout;
  Notes, selection, rails, shadows; Fix 1 channel strip (variant A track block on top, recommended,
  and variant B at the bottom); Fix 2 track header (today vs proposed at 320 and 220 px, column
  priority table); Fix 3 Sections menu staying open. Open decisions: channel-strip variant A or B;
  arm/monitor as filled tiles (today) or glyph lamps (proposed); header column priorities.
- **Channel strip approved (2026-11-11):** variant A, with two user changes applied to the board:
  Mute / Solo move under the fader (and its readout), above Output, in both strips; Width is drawn as
  the kit fan of rays with two wavefronts, as the app paints it today. Still open on the board:
  arm/monitor look, header column priorities.
- **Board corrected against the running app (2026-11-11)** after the user's screenshots: knobs are a
  pointer on a field disc (no arc); width is the kit fan; fader + meter carry the dB scale
  (6 … −48) between them, L / R under the inspector meter; counters are seven-segment; toggle chips
  (A n, T n, 1 BAR, READ, chain) light peacock; lower-panel tabs sit centred in the status row; new
  artboard "Chrome and roll as built" records the transport, tool row, global band, status row and a
  roll excerpt. Library files corrected to match (knob, chip, tabs, fader, level meter, track state
  button, window).
- **UI10.2 approved (2026-11-11).** Board: [UI10 Component Library](https://claude.ai/artifact/6RnHn2NuooPMSTYongnQqW). Approved as drawn:
  channel strip variant A (with Mute / Solo under the fader and the width fan); the mixer Record
  section becomes TRACK at the top; arm and monitor become glyph lamps (danger target, accent
  speaker, no filled tile; M and S stay the only filled lamps); track-header columns on the first
  line, right to left … · S · M · monitor · arm · automation mode · A n · T n · ◆N · inline notes,
  list-wide columns, dropped whole into the overflow from the end of that order as the header narrows
  (mode and A n from 300 px, T n from 360, ◆N from 400, notes from 440), compact rows keeping the same
  column centres; Sections menu stays open while toggling; the lower-panel tabs become flat text
  EDITOR · MIXER · FX RACKS in the status row (10-px uppercase, secondary off, accent shown, 1 × 10
  divider between items, 20-px hit targets), as BROWSER. Italian legacy labels ("Normale", "Note
  selezionate") are renamed in English in UI10.3.
- **UI10.3 done (2026-11-11).** Moved into the kit (`UI/ComposerStyleKit`, 1.5.0): `PowerButton`, `TapButton`,
  `SlotButton`, `TrackStateButton` (now glyph lamps: armed target danger, monitor/notes accent, no
  filled tile), `MuteSoloButton`, `ModChip`, `DetachButton`, `WidthKnob` (the app keeps only its range
  and text), plus new `TextToggle` and `SegmentedControl`. The app's private copies in
  `ChannelStrip.h`, `TrackStateButton.h` (deleted) and `RackEditor.cpp` are gone; every surface uses
  the kit classes. The status row's lower-panel switch is flat text EDITOR · MIXER · FX RACKS with
  divider ticks, BROWSER the same `TextToggle`. Browser and Settings › Startup use the kit segments
  (Startup now lights peacock). The kit `LookAndFeel` honours a button's own text colour, so the
  inspector's record-mode word and bypassed slot labels show the colours the app already set. The
  colour picker content is `Source/ColourPicker.h` (JUCE's `ColourSelector` is in juce_gui_extra,
  which the kit does not link). English labels replace the legacy Italian ones in the roll inspector,
  the tool row (Length, Straight / Triplet / Dotted, 1 bar) and the roll's accessible text.
  Decisions: menu buttons stay kit-painted TextButtons/ComboBoxes with the "▾" convention (no new
  class); the knob cell and section headings move with UI10.4's shared section model, list rows with
  UI10.7's shared plugin list. Proof: kit tests 1/1 (new widget checks), app build and ctest 9/9;
  gallery and `UI/Library/snapshots/` refreshed. Not verified: the running app (visual and gestures);
  status/undo messages in `ProjectSession.cpp` and a few dialogs are still Italian.
- **Menu margins (2026-11-11, after the user's app check):** section headers had JUCE's default size
  (1.5 × the 26-pixel row and 1.25 × the width), which padded every sectioned menu; the kit now sizes
  them as 22-pixel caption rows (kit test). Six command names with "…" rendered as mojibake and are
  now UTF-8. Kit tests 1/1, app ctest 9/9. User GUI check of UI10.3: approved except these margins.
- **UI10.4 done (2026-11-11).** Inspector: name with arm/monitor, then a Track block (record mode,
  offset, Chain, PDC wait, Lanes), then Input, Trim, Inserts, Sends, Automation (mode chip, full
  width, no caption), Pan / Width, fader and meter, Mute / Solo, Output. Mixer strip: the Record
  section is TRACK at the top of the sections (menu entry "Mixer: show track (arm and monitor)"), Mute
  / Solo under the fader readout, the approved spacing (8 / 5 / 6 px padding, 3 px rows, 12 px
  between groups). Both strips keep the kit components of UI10.3; the inspector's headings use the new
  kit `paintSectionHeading`. Decision: the order is shared by convention and by these two builders,
  not by a new layout engine, since the mixer's fixed bottom and shared row heights differ from the
  inspector's scrolling column; the knob cell stays knob + labels laid out by each host. Proof: kit
  tests 1/1 (heading check), app ctest 9/9, real-component renders
  (`UI/Library/snapshots/channel-strip.png`, `mixer.png`) compared with board "Fix 1": order, the
  Track block, the full-width automation chip and M/S under the fader match. Not verified: the
  running app and gestures.
- **UI10.5 done (2026-11-11).** Kit `layoutHeaderControls` (with `HeaderColumns`, `HeaderSlot`,
  `HeaderRowKind`) owns the header layout; `Arrangement.cpp` places every control from it and the
  hand-written coordinates and the three `nameWidthFor` copies are gone. Columns are list-wide and
  decided from the list's header width, so nested rows keep them. User decision: the default header
  column is 320 pixels (at 260 the mode chip and A n would not fit beside a 72-pixel name). Changes
  from the board, by evidence: targets stay 20 pixels on compact rows (the accessibility checks
  require 20-pixel hit targets on every D18 height), so compact rows differ by the smaller name only;
  route slots appear only on large rows' second line (the old inline slots on wide compact rows are
  gone, as the board shows). Tests updated to the approved behaviour: the D66 T 2 check widens the
  header to 380 (T n from 360), the D19 route check uses large rows. Proof: kit tests 1/1 (column
  alignment at every height, kinds, narrow/wide drops, MONO span, nested rows), app ctest 9/9, real
  render `UI/Library/snapshots/track-header.png` (columns aligned from Piano to the master). Not
  verified: the running app and gestures.
- **UI10.6 done (2026-11-11).** Kit `ToggleMenuItem` (a `PopupMenu::CustomComponent` that is not
  triggered automatically): click, Return or Space toggles and the row repaints its tick, the menu
  stays open; Escape, a click outside or the Sections button close it. The mixer's Sections menu is
  built from it, each row still the registry command with its live shortcut. Proof: kit tests 1/1
  (no automatic trigger, Return/Space toggle, disabled row inert), app ctest 9/9. Not verified: the
  open menu in the running app.
- **UI10.7 done (2026-11-11).** `PluginPicker` now hosts the Browser's `PluginList` (one component):
  focused search, Maker | Category segment, an optional leading row ("New rack" for inserts, "New
  instrument rack" for an empty instrument slot), FAVOURITES, RECENT (last eight, per user), then
  instruments/effects grouped by maker or category; one row per plugin with every installed format in
  the caption, the preferred one first, the row's context menu loading another. Typing selects the
  best match (favourites first, then names starting with the query); Return or double-click loads,
  Escape in an empty search closes. No menu lists plugins any more: empty instrument slots, "Add
  audio effect…" and the mixer "+", New FX send… and Monitor FX add open the picker directly beside
  the slot (or at the pointer); slot menus keep short entries (Load audio effect…, Insert effect
  before/after…, Choose/Replace instrument…, the rack's Plugin…). New per-user settings: recent
  plugins and Settings › Plugins › Preferred format (AU | VST3, AU by default on macOS). The Browser
  shows the merged rows too. Proof: app ctest 9/9 including the new `UI10.7 plugin picker list`
  check (merged formats and preferred format, the setting switching it, New rack first and run by
  Return, search selection and load, RECENT, category grouping). Not verified: the open picker in the
  running app, its anchoring beside each slot, real AU/VST3 duplicates.
- **After the user's app check (2026-11-11):** inspector labels lost JUCE's default inner border, so
  captions, readouts and names align with the headings and controls; call-outs (the plugin picker,
  mapping editors) are a solid panel with the divider edge (kit `drawCallOutBoxBackground`, no
  translucency or shadow); the picker's context line used a raw "·" and showed mojibake, now UTF-8.
  Kit tests 1/1, app ctest 9/9, inspector render checked for the common left edge.

- **Contrast pass (2026-11-11):** a selected strip or header filled with `field`, the fill of its own
  slots and buttons, so they vanished; selection now keeps `panel` and the accent edge alone marks it
  (plain list rows keep `field`). Kit tests 1/1, app ctest 9/9, mixer render checked. Then approved by the
  user on the board's "Fix 5 · Contrast pass" artboard and applied app-wide (tokens 1.10.0):
  `controlEdge` (= `barLine`, 1.8:1 on panel) on every unlit field control through the kit
  (`drawButtonBackground`, combo boxes, text fields and value boxes, editable labels, segmented
  controls, mode chips, checkboxes, knob rims, fader grooves; the arrangement's record-mode and
  weld/playlist chips); `peacock` #336A64 (text 5.0:1); `disabled` #74847D (3.72:1 on field), which
  also replaces the ad-hoc 35-40 % alpha fades (mute/solo, route buttons, arm/monitor, rack keys).
  Found on the way: the arrangement's own header rows also filled the selection with `field` (now
  panel plus the selection edge); a lit accent button wrote light text at 1.88:1 (labels on lit fills
  now follow `foregroundFor`); the inspector's offset value box kept JUCE V4 colours because the
  kit look became the default only after the strip was built (now installed first); "Valori
  diversi" is "Mixed values". Kit tests 1/1 with new contrast, edge and lit-label checks; app ctest
  9/9; mixer, track-header, inspector and Monitor FX renders checked.
- **Lighter field (2026-11-11):** approved on "Fix 5b · Lighter field": `field` #1F2F32, 1.16:1 on
  panel (1.10 before), the lightest value that keeps danger (4.65) and disabled (3.53) above their
  floors; edge on field 1.56, its kit floor now 1.5. Tokens 1.11.0.
- **Fix 6 · Header without "…" (2026-11-11):** approved on the board's "Fix 6 · Header without …
  (merged menu)" artboard. The overflow button and `HeaderSlot::overflow` are gone; the controls end
  8 px before the meter (1 px before); the track context menu absorbs the overflow entries (mute,
  solo, record enable, MIDI monitoring, MIDI and audio input, audio input monitoring, input groups,
  audio interface output) in sections Play and Record · Input · Routing · Editing · Organise, with
  ticks for on/off entries; every non-local entry goes to the registry. Audio input monitoring,
  formerly the "…" button's "A"/"A!", is the monitor glyph's badge (`TrackStateButton::setBadge`).
  Tests: no overflow button, 8 px meter clearance, every former entry and the sections in the menu,
  no record/input entries on a bus. Kit 1/1, app ctest 9/9, header render checked.
- **Fix 7 · Soft depth instead of the edge (2026-11-11):** variant C of the board's "Fix 7 · Soft
  depth instead of edge" artboard, chosen by the user: buttons, slots, combos and chips are raised
  (1 px top light, 2 px soft shadow under a body 2 px shorter than the bounds); text fields, value
  boxes, editable values, segment tracks and fader grooves are recessed (inner top shadow, bottom
  light); the `controlEdge` edge shows on hover only (checkboxes keep it); lit and pressed sit flat;
  disabled is flat panel with a divider edge. Difference from the board: the shadow sits inside the
  control's bounds (JUCE paints within a component), so the raised body is 2 px shorter. Accepted
  trade-off: 1.54:1 top light and 1.38:1 shadow at rest instead of the edge's 1.81:1. Kit tests for
  raised, recessed, hover edge and the flat lit state; kit 1/1, app ctest 9/9; mixer and inspector
  renders checked against the board.
- **Focus ring only from the keyboard (2026-11-11, after the user's app check):** a click left the
  accent focus ring on the clicked button (e.g. S). The kit's `showsFocusRing` remembers the last
  pressed component (global mouse listener) and draws the ring only for focus that came another way
  (Tab, arrows, commands); every kit control, the record-mode chip, the automation chips and the
  arrangement's own small buttons use it. Text fields keep their focus edge. Builds and tests pass;
  the behaviour is visible only in the running app (not automatable headless).
- **Route slot menus open beside the slot (2026-11-11, after the user's app check):** the header's
  In, Out and FX slots ran their registry command, which anchored its menu to the inspector's copy.
  `menuAnchor::ScopedAnchor` lets a control name itself as the anchor for the command it runs;
  `menuOptions` and the plugin pickers use it before the inspector and mixer fallbacks. Shortcuts
  still open beside the inspector. App ctest 9/9; placement visible only in the running app.
- **One body height for every control state (2026-11-11, after the user's app check):** lit and
  pressed buttons filled the shadow strip and recessed fields used the full height, so buttons and
  fields no longer lined up. Every opaque button now uses `controlBody` in every state, keeping its
  shadow when lit or pressed (only the top light goes); recessed editors, value boxes and labels and
  the segment track use the same body; value boxes lose their own outline. Kit tests for one body
  height and the lit shadow; kit 1/1, app 9/9; transport and inspector renders checked.
- **Raised fields, readable mode chips, one lit colour (2026-11-11, after the user's app check):**
  text fields, value boxes and editable values are raised like buttons (variant B for fields, user
  decision); recessed stays for fader grooves and segment tracks. The automation mode word is 11 px
  (was 8-10). COUNT / 1 BAR, TAP and MONITOR FX lit in `accent`, unlike READ and the other lit
  chips; they now light in `peacock`, as approved for lit chips. Kit 1/1, app 9/9, renders checked.
- **Closing (2026-11-12):** the user ran the final visual test in the app and confirmed it. Every component and
  view file now names a snapshot rendered from the real components (39 were `pending`): the kit gallery, slider
  travel and context menu from the kit tests; the window, transport, tool row, rulers, arrangement, piano roll,
  command palette, settings, startup, drawers, FX rack, lanes and node renders from the app's checks
  (`--render-commands`, `--d63-lanes`, `COMPOSER_NODE_SNAPSHOTS`); and four from the new render-only
  `Tests/LibrarySnapshotChecks.h` (`ProjectSessionTests --library-snapshots <folder>`): plugin picker call-out,
  colour picker, range overlay, plugin window sidechain header. Several files share one image (eleven point at
  `kit-gallery.png`); timeline rulers, arrangement and piano roll are crops of `window.png`. The standalone
  `D61-Lanes` render was rejected because it paints without the kit look; `track-lanes.png` is the main window's
  arrangement instead. `UI/ComposerStyleKit/VALIDATION.md` marks its two `UI/DESIGN.md` mentions as historical.
  Kit ctest 1/1, app ctest 10/10. Not verified by the agent: the snapshots were inspected in part, not all 26 new
  images; the plugin window is shown by its header only, since a plugin's own editor cannot be rendered headless.
