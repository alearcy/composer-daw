# F04 — Context menu anchoring

## Status

Implemented 2026-11-02. Automated: `checkMenuAnchoring` and the full ctest suite pass; the app
launches. The GUI gestures below remain the composer's acceptance.

2026-11-11: `checkMenuAnchoring` failed once ("A hidden window offers no anchor") because it compared
every fallback with a pointer position read once at its start, so a real mouse move during the run
broke it. Each fallback is now checked as a 1×1 area at the pointer read just before or after the
call. `ctest -j2 --repeat until-fail:3`: 9/9 passed. Not run with the mouse deliberately moving.

## Problem

Several menus open far from where they were invoked. They pass the whole arrangement as the
`PopupMenu` target (`withTargetComponent(arrangement)`), so JUCE aligns them to that component's
edge: sends, new FX send, effect slot, audio input, track routing (input/output), bus output and
instrument (`MainComponent.cpp`). The channel-strip callbacks (`onSendsMenu`, `onOutputMenu`, …)
do not pass the control that was clicked.

## Rules

1. **Opened from a control** (send slot, input/output selector, effect or instrument slot, any
   button or field that opens a menu): the menu opens under that control, left-aligned to it
   (`withTargetComponent(control)`). JUCE's own flip at the screen edge stays.
2. **Opened by a right-click on a free area** (lane, ruler, roll, header background): the menu
   opens at the pointer.
3. **Opened by a shortcut or Commands search** (no click): the menu opens under the matching
   control of the selected track when that control is visible on screen; otherwise at the pointer.
4. No menu uses a large container (arrangement, roll, main component) as its target.

Applies to every menu in the app: arrangement, track headers, channel strip, mixer, piano roll,
rulers, transport and the sidechain header.

Out of scope: menu look, contents and order; the native macOS menu bar (F05).

## Design

- `Source/MenuAnchor.h` builds every host menu's `PopupMenu::Options` as a target screen area: the
  anchor's screen bounds when it is on screen (showing and not clipped by a viewport), else the 1×1
  pointer area. A screen area, not an attached target, so a strip rebuilt while the menu is open
  does not dismiss it.
- Click path: strip and mixer menu buttons are pointer-only, so the host passes the component under
  the pointer (`menuAnchor::clicked()`) to the `show…Menu` function.
- Shortcut path: menu controls carry a kind tag (`input`, `output`, `instrument`, `effect:<slot>`,
  `sends`, `newSend`); `MainComponent::menuOptions` finds the tag in the channel strip, then in the
  selected track's mixer strip, else uses the pointer.
- Controller-lane menus (painted "+" and lane header) and the folder-membership menu open at the
  pointer.

## Acceptance

- Automatic: a test of the helper — with an anchor, the target area equals the anchor's screen
  bounds; with a hidden or missing anchor, it is the 1×1 pointer area. A grep check that no call
  site targets `arrangement` or another container.
- GUI: from the channel strip, a send slot, the input selector, the output selector, an effect slot
  and the instrument slot each open their menu directly under the clicked control, also at the
  bottom and right edges of the screen. The same commands from shortcuts open under the selected
  track's control, or at the pointer when the strip is hidden. A right-click on a lane and on the
  ruler opens at the pointer.
