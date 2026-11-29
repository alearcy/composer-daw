# UI05 — Dark surface adoption · evidence

[Specification](../Specs/UI05-Dark-Surface-Adoption.md)

## Validation

2026-10-26: `rtk cmake --build build-tracktion-matched --parallel 4` succeeded for the app, `ProjectSessionTests`, `TransportTests`, `TracktionProbe` and `ComposerEditing`. `rtk ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4 (MidiEditing, ProjectSession, Transport, TracktionFeasibility). The kit's own suite stayed green (1/1).

Rendered regression checks now run against the dark palette: header strips show track colours, part fills keep their track colour when selected, velocity keeps the track colour with the selection on its handle, a reset header returns to the neutral panel surface, a moved part adopts the destination colour and undo restores it, and the default track colour must equal `composer::style::colours::tracks[0]`. Test expectations were updated only where they encoded the removed ivory/darkened-selection visuals. Native renders from those checks (`/tmp/d22-colours.png`, `/tmp/d22-roll-colours.png`) were inspected: dark window, arrangement, track column, ruler, grid, notes and velocity lane, with readable labels.

Not claimed: GUI gestures, keyboard traversal, VoiceOver, plugin windows, listening, hardware, real-time or Windows. The user performs GUI acceptance separately.
