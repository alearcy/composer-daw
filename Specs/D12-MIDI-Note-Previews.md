# D12 — MIDI note previews in arrangement parts

Status: DONE, 2026-10-25. Depends on D03. Requested 2026-10-25.

## Scope and acceptance

Show a miniature note preview inside each MIDI part in the arrangement when it contains notes. The supplied reference image illustrates the intended behavior: horizontal note marks show start position and duration, while vertical position conveys pitch. Retain the application's PRODUCT.md/DESIGN.md visual language.

- Derive previews from the existing Tracktion MIDI content; do not maintain a second editable note model.
- Align notes with the part's displayed musical time and clip drawing to its visible bounds. Empty parts have no note marks; single notes, chords and long notes remain legible.
- Refresh after note creation, movement, resizing, deletion, import, undo/redo and project reopening; follow arrangement scrolling and zoom.
- Preserve part labels, selection visibility and existing click/drag behavior. The preview is read-only; note editing remains in the piano roll.

## Validation

Verify timing/pitch mapping with a known MIDI fixture and manually compare its preview with the piano roll. Check empty parts, chords, short/long notes, zoom/scroll, editing refresh and save/reopen. Record automated checks and GUI gestures separately; listening/hardware are not evidence for this visual task.


## Implementation and evidence — 2026-10-25

- `ProjectSession::notes(part)` reads any live Tracktion MIDI part without changing selection or history. The existing selected-part query reuses it. No additional editable model or save format.
- Arrangement paints white note marks below the label, over the existing green/rust part fill and selection outline. Local start/duration map across the part width; pitch ascends vertically using a centred range of at least one octave. Short notes occupy at least one logical pixel. Marks clip to the part; offscreen parts are skipped. Existing refresh callbacks cover editing, import, undo/redo and reopening.
- **Build:** `rtk proxy cmake --build build-tracktion-matched -j 4` passed, using the local Tracktion/JUCE pairing.
- **Automated:** `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4. Added ProjectSession checks for empty/single/chord/short/long notes, exact timing and pitch order, boundary clipping, translated/scaled geometry, unselected/stale identities, editing, deletion, undo/redo and save/reopen. Tracktion reorders notes after timing edits; assertions do not assume stable array positions.
- **GUI launch and gestures:** rebuilt app launched through CUA. Imported `Examples/MIDI-Preview-D12.mid`: simultaneous C4/E4/G4 (four, one and quarter beats), followed by C5 from beat four for four beats. Visually compared preview with piano roll. Created, moved, resized and deleted an extra note; undo restored its resized mark and redo removed it. Dragged the part across time/tracks; checked piano-roll zoom, arrangement horizontal scrollbar, empty selected part and populated unselected part. Saved `/private/tmp/D12-GUI.composer`, reopened it and observed the same preview.
- **Limits:** arrangement currently has a fixed time scale; no arrangement zoom control was added. Scaled geometry is tested automatically; the existing zoom buttons affect the piano roll. Dense or very wide pitch ranges necessarily compress into the miniature. Large-project repaint performance and exhaustive VoiceOver were not measured.
- **Listening/hardware:** not run; this is a visual task. No DSP or scheduling changes.


## Fixed track column — 2026-10-25

User follow-up: keep the track column visible during horizontal scrolling.

- Timeline paints the 130px track column at the viewport's horizontal origin, above clips and the playhead. Vertical track alignment follows the existing viewport. Scroll changes invalidate the timeline. Header clicks and context-menu targeting use the same fixed boundary; the top-left corner does not seek or select hidden parts.
- **Build:** `rtk proxy cmake --build build-tracktion-matched --target ComposerDAWApp ProjectSessionTests -j 4` passed after CMake reconfiguration.
- **Automated:** `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4. A rendered-image regression compares the entire visible header region before/after a 400px horizontal scroll. A second check combines horizontal and vertical scrolling and selects the corresponding track through the fixed header.
- **GUI:** rebuilt app reopened `/private/tmp/D12-GUI.composer`; scrollbar moved to approximately 439px. Track names, selection stripe and divider remained at the left while ruler/parts moved. Clicking the second fixed header selected `Preview | ch 1`. Right-click entered a popup state and Escape returned to the arrangement; the popup itself was not captured by CUA, so rename/delete execution was not repeated.
- **Limits:** exhaustive accessibility and large-project repaint performance were not checked. No listening/hardware checks apply to this visual fix.
