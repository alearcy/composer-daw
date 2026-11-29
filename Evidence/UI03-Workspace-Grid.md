# UI03 — Workspace grid, density and chrome · evidence

[Specification](../Specs/UI03-Workspace-Grid.md)

## Validation

2026-10-26: kit 1.2.0. `rtk ctest --test-dir build-style-kit` 1/1 passed. New checks: header controls inside every D18 preset without overlapping the name, density switching at 30 pixels, workspace containment and editor/divider/status ordering at 1024×640, 1440×900, 900×600, 300×200 and empty bounds, inspector visibility threshold, and portable token parity for the eight new metrics plus the corrected `folderHeight`. Native preview re-rendered and inspected.

Not claimed: the app's own window layout was not migrated to `layoutWorkspace` (see [UI05](../Specs/UI05-Dark-Surface-Adoption.md)); no gestures or VoiceOver.
