# UI02 — Piano roll rendering pack · evidence

[Specification](../Specs/UI02-Piano-Roll-Pack.md)

## Validation

2026-10-26: kit 1.1.0. Debug build with the paired Tracktion JUCE checkout succeeded and `rtk ctest --test-dir build-style-kit --output-on-failure` passed 1/1. New checks cover pitch naming and black-key classes, top-down row mapping and invalid keybeds, grid tiering and suppression, lane stacking/velocity pinning/clamping/overflow, lane-header hit rectangles, the controller catalogue, pixel-distinct note states, keybed row rendering, subdivided grid suppression, empty/continuous/switch lanes, non-finite input rejection and token parity for the 16 new roll metrics. The native gallery render (1200 × 1210) was inspected; it exposed and fixed a mirrored black-key edge, clipped note labels at 12-pixel rows, antialiased 1-pixel lines and an unfilled roll area. See [kit validation](../UI/ComposerStyleKit/VALIDATION.md).

Not claimed: preview window launch, gestures, VoiceOver, adoption in `Source/PianoRoll.cpp`, and the controller-lane behavior registered as [D28](../Specs/D28-MIDI-Controller-Lanes.md).
