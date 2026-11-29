# D42 — Tempo track with drawable tempo · evidence

[Specification](../Specs/D42-Tempo-Track.md)

## Validation

2026-10-29, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `rtk cmake --build build-tracktion-matched --parallel 6` succeeded;
  `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 5/5.
- `Tests/TempoTrackChecks.h`: insert/remove/ramp/move/replace-range/scale arithmetic; invalid maps refused;
  parts keep beats; one undo per write; height clamp, collapsed state and map survive save/reopen.
  Lane gestures on a standalone `TempoLane`: click adds a snapped point (one undo), two selected points
  move with a live label, freehand writes 33 ramped points over two bars at 1/16, Shift-drag writes a
  line, erase keeps the first point, ramp toggle, delete refuses the first point, double-click field
  commits on Enter, chevron collapses, ruler clicks fall through.
- `Tests/CommandChecks.h`: 110 actions; insert at playhead and collapse via the registry.
- Older timeline checks now offset their pixel coordinates by the tempo row (rows start under it).

Not claimed: GUI launch screenshot, native gestures, the lane updating live during a Conductor pass
(code path only), VoiceOver, Release and Windows.
