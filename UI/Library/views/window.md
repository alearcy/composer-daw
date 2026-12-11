---
name: Window
kind: view
kit: composer::style::layoutWorkspace, WorkspaceRects
status: mixed
source: [Source/ProjectTabs.cpp, Source/MainComponent.cpp, Source/MainComponentLayout.cpp]
components: [project-tabs, transport-bar, tool-row, tabs, chip, menus]
snapshot: snapshots/window.png
---

# Window

## Anatomy, top to bottom
1. macOS system menu bar (File, Edit, View, Window; settings in the app menu). On Windows a flat
   in-window menu row (`menuBarHeight` 28) with the project name, Commands… and the settings glyph.
2. [Project tabs](../components/project-tabs.md), 30, always shown (D111). Everything below belongs to the front tab's project.
3. [Transport bar](transport-bar.md), `transportHeight` 40, recessed, casting a region shadow.
4. Body:
   - **Left drawer**: the [channel strip](channel-strip.md) at `inspectorWidth` 208, full height from
     below the transport to the status row. Hidden, it gives its width back.
   - **Centre**: the [arrangement](arrangement.md) with its [tool row](tool-row.md) (28), and below a
     6-pixel drag divider the **lower panel**: Editor (piano roll, the [ARA editor](ara-editor.md) for an ARA audio part, or the [audio editor](audio-editor.md) for a plain one), Mixer or FX Racks, one at a time,
     chosen by the [tabs](../components/tabs.md) centred in the status row. The lower panel closes, maximises and keeps its working state;
     Editor and Mixer share a height of at most 42 % of the body (never below 160); FX Racks keeps
     its own height (the window minus 394 when opened), saved with the project.
   - **Right drawer**: Playlist, Monitor FX or Browser, one at a time, full height ([side drawers](side-drawers.md)).
5. Status row, `statusHeight` 24: the channel-strip toggle glyph at the left, the lower-panel tabs
   centred, the status message and the BROWSER toggle at the right (flat text: `text`, `accent`
   while shown).

## Metrics
`workspacePadding` 12; minimum window 1024 × 640 below the project tabs. The left drawer appears from 1024 wide.

## Rules
- Regions are separated by spacing and background roles only, never rules.
- The project name lives in the window title on macOS.
- Open issue: the app still keeps its own grid instead of `layoutWorkspace` (tracked since UI03).
- Motion (UI13): the channel strip and the right dock slide in and out over `slow` and the centre
  resizes with them; the lower panel opens, closes and changes height over `slow` (a divider drag
  stays one to one); switching lower-panel tabs cross-fades over `base`. A window resize never animates.
