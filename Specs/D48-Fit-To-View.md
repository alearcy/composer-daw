# D48 — Fit to width and fit to height (W/H) in both surfaces

## Status

Specified 2026-10-30 from the composer interview; implemented 2026-10-30; accepted by the composer 2026-10-30. Builds on [D18](D18-Track-Heights.md) (track
heights), [D14](D14-MIDI-Editor-Panel.md) (piano-roll zoom) and [D17](D17-Commands-And-Keybindings.md)
(registry).

## Requirement (composer interview, 2026-10-30)

1. **Fit width, arrangement.** Scales the arrangement horizontally so all content, from bar 1 to the
   end of the last part (or the project end, whichever is later), fills the visible width; scrolls
   to the start. Selection is ignored.
2. **Fit width, piano roll.** Scales the piano roll horizontally so the whole edited part fills the
   visible width (D46: the span of the visible parts); scrolls to its start. Selection is ignored.
3. **Fit height, arrangement.** All visible tracks, whatever the selection (amended 2026-10-31),
   get one equal height that fills the visible track area, clamped to 24–320 px (D18). It changes
   the stored track heights, one undo step. Tracks that cannot fit at 24 px stay at 24 px.
4. **Fit height, piano roll.** The lowest-to-highest pitch of the selected notes, else of all
   visible notes, fills the visible note area through a new piano-roll vertical zoom (row height);
   scrolls to the range. If the range cannot fill the area even at the maximum row height, or there
   are no notes, the command does nothing.
5. **Toggle back.** Invoking the same fit again, with no zoom, scroll, height or window-size change
   in between, restores the zoom, scroll and (arrangement height) the track heights from before the
   fit; the height restore is its own undo step. In the arrangement W and H toggle independently
   (amended 2026-10-31): each restores only its own axis (width: zoom and x scroll; height: track
   heights and y scroll), in any order.
6. **Arrangement zoom.** The arrangement gains horizontal zoom in/out commands, range 2–120 px per
   beat, default 18 (today's fixed scale), keeping the left edge beat. At low zoom bar lines and
   labels thin to every 2nd, 4th, 8th... bar (lines ≥ 8 px, labels ≥ 40 px apart) in both surfaces;
   a bar starting a new meter always stays.
7. **Piano-roll zoom.** Row height 6–24 px per `UI/DESIGN.md`, default 18 (today's height); the
   keybed, pitch rows, notes and ghost cues follow it. Horizontal 2–320 px per quarter (was 32–320)
   so a long part can fit. The fitted range is centred vertically.
8. **Persistence.** Arrangement horizontal zoom, piano-roll horizontal zoom and row height are saved
   in the project as view state: not undoable, no schema bump (older files open at defaults).
   The arrangement W/H fits still active at save are saved too (amended 2026-10-31): after
   reopening, the fitted scroll returns, W and H are lit and toggle back. A different window size
   at reopen ends them, as a resize does.

## Commands

Through the registry, Actions list, Commands search and the View menu, with assignable keystrokes
and live bindings in menus/tooltips (D17):

| Command | Default | Enabled |
|---|---|---|
| Fit arrangement width | W | arrangement focused |
| Fit arrangement height | H | arrangement focused, at least one visible track |
| Fit piano roll width | W | editor open and focused |
| Fit piano roll height | H | editor open and focused (no-op per point 4) |
| Zoom arrangement in / out | ⌘= ⌘+ / ⌘− | arrangement focused |

The existing piano-roll zoom in/out keep ⌘= ⌘+ / ⌘−, now enabled only when the editor is focused.
A key bound to several commands runs the one that is enabled; the keybinding editor does not
report these focus-separated pairs as conflicts. Plain-letter keys never fire while a text field
has focus.

## Edge cases

- Empty project: fit width uses the project end (or 16 bars when it is earlier).
- Fit height with a folder collapsed: its hidden children are not counted.
- Resizing the window after a fit does not refit; it only clears the toggle-back state.

## Validation

2026-10-30, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `cmake --build build-tracktion-matched --parallel 6` succeeded and
  `ctest --test-dir build-tracktion-matched --output-on-failure` passed 5/5.
- `Tests/FitViewChecks.h` covers: bar thinning (stride, new-meter bar kept); one key dispatching to
  the enabled command of the focused surface; arrangement zoom, fit width to the last part end and
  toggle back to zoom and scroll, refit after an intermediate zoom; fit height on a selected range
  sharing one height in one undo step, toggle back; W and H toggling independently in any order and
  both still lit and toggling back after save and reopen (2026-10-31); zoom clamping,
  reset on a new document and save/reopen; piano-roll fit height no-op on a narrow range, fit to
  pitches 36–84 in view, toggle back; fit width of the whole part and toggle back.
- `CommandChecks` (165 actions, defaults without silent conflicts); the menu-bar check now expects File, Edit, View.

Not claimed: native GUI launch and gestures, Release and Windows.
