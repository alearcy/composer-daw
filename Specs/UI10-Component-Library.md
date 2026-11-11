# UI10 — Component library, kit consolidation and layout fixes

Status: approved 2026-11-11 (interview and approval the same day). UI10.1 done 2026-11-11; next: UI10.2 board.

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
Input · Trim · Inserts · Sends · Automation mode · Pan / Width · Mute / Solo (Mono on master) ·
Fader and meter · Output · Name. Track-level concerns that are not part of the signal path — Timing
(offset, chain latency, PDC wait), Monitoring and Record (arm, monitor, record mode, lanes) — gather
in one block, at the top or the bottom of the inspector; the board shows both and the user picks.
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

