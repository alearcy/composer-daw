# UI03 — Workspace grid, density and chrome

## Scope

Define the window grid and the remaining chrome vocabulary the kit lacked, so no surface invents its own margins:

- Tokens: `transportHeight` 40, `inspectorWidth` 208, `statusHeight` 24, `tabHeight` 28, `workspacePadding` 12, `minimumWindowWidth` 1024, `minimumWindowHeight` 640, `railWidth` 2; `folderHeight` corrected from 26 to 24.
- `layoutWorkspace(bounds, editorOpen)`: padded transport, tool row, status line, optional bottom editor with a 6-pixel drag divider, left inspector at 1024 logical pixels and above. Every rectangle stays inside the supplied bounds.
- `layoutTrackHeader` reports `HeaderDensity`: 20-pixel M/S/record targets and 13-pixel names from 30 pixels of row height; 16-pixel targets and 11-pixel names below that. Folder rows use the track row height; `folderHeight` is only the floor, so folders can never be taller than their tracks.
- `LookAndFeel::drawTabButton` for the bottom Piano Roll/Mixer switch.

## Invariants

- No behavior, routing or editing change. The host still owns window resizing policy; the layout helper is advisory and tested for containment.
- Density never hides M/S/record without the existing overflow path.
- Native text fields keep their editing behavior.

## Validation

2026-10-26: kit 1.2.0. `rtk ctest --test-dir build-style-kit` 1/1 passed. New checks: header controls inside every D18 preset without overlapping the name, density switching at 30 pixels, workspace containment and editor/divider/status ordering at 1024×640, 1440×900, 900×600, 300×200 and empty bounds, inspector visibility threshold, and portable token parity for the eight new metrics plus the corrected `folderHeight`. Native preview re-rendered and inspected.

Not claimed: the app's own window layout was not migrated to `layoutWorkspace` (see [UI05](UI05-Dark-Surface-Adoption.md)); no gestures or VoiceOver.
