# D12 — MIDI note previews in arrangement parts

Status: DONE, 2026-10-25. Depends on D03. Requested 2026-10-25.

## Scope and acceptance

Show a miniature note preview inside each MIDI part in the arrangement when it contains notes. The supplied reference image illustrates the intended behavior: horizontal note marks show start position and duration, while vertical position conveys pitch. Retain the application's PRODUCT.md/DESIGN.md visual language.

- Derive previews from the existing Tracktion MIDI content; do not maintain a second editable note model.
- Align notes with the part's displayed musical time and clip drawing to its visible bounds. Empty parts have no note marks; single notes, chords and long notes remain legible.
- Refresh after note creation, movement, resizing, deletion, import, undo/redo and project reopening; follow arrangement scrolling and zoom.
- Preserve part labels, selection visibility and existing click/drag behavior. The preview is read-only; note editing remains in the piano roll.

## Fixed track column — 2026-10-25

User follow-up: keep the track column visible during horizontal scrolling.

- Timeline paints the 130px track column at the viewport's horizontal origin, above clips and the playhead. Vertical track alignment follows the existing viewport. Scroll changes invalidate the timeline. Header clicks and context-menu targeting use the same fixed boundary; the top-left corner does not seek or select hidden parts.
- **Build:** `rtk proxy cmake --build build-tracktion-matched --target ComposerDAWApp ProjectSessionTests -j 4` passed after CMake reconfiguration.
- **Automated:** `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4. A rendered-image regression compares the entire visible header region before/after a 400px horizontal scroll. A second check combines horizontal and vertical scrolling and selects the corresponding track through the fixed header.
- **GUI:** rebuilt app reopened `/private/tmp/D12-GUI.composer`; scrollbar moved to approximately 439px. Track names, selection stripe and divider remained at the left while ruler/parts moved. Clicking the second fixed header selected `Preview | ch 1`. Right-click entered a popup state and Escape returned to the arrangement; the popup itself was not captured by CUA, so rename/delete execution was not repeated.
- **Limits:** exhaustive accessibility and large-project repaint performance were not checked. No listening/hardware checks apply to this visual fix.

## Evidence

[History and evidence](../Evidence/D12-MIDI-Note-Previews.md).
