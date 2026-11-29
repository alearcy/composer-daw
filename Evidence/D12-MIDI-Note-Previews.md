# D12 — MIDI note previews in arrangement parts · evidence

[Specification](../Specs/D12-MIDI-Note-Previews.md)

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
