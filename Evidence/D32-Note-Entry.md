# D32 — Piano-roll note entry and two-edge resizing · evidence

[Specification](../Specs/D32-Note-Entry.md)

## Follow-up — 2026-10-28: separate Paint and Draw lengths

The composer refined this: Paint must use the Durata value, not the last length used, while switching
back to Draw must restore the last Draw length. The implementation now keeps `drawLastLength` for Draw
only; Paint reads `noteLength` directly, and a Paint stroke never changes `drawLastLength`. See
[D36](../Specs/D36-Paint-Draw-Length-Memory.md).

## Validation

2026-10-28, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

Automatic evidence:

- `rtk cmake --build build-tracktion-matched --parallel 6` succeeded and
  `rtk ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4.
- `rtk cmake --build build-style-kit --parallel 6` succeeded and
  `rtk ctest --test-dir build-style-kit --output-on-failure` passed 1/1.
- `Tests/ChromeAndToolsChecks.h` covers: the first proposal, Snap and Durata seeding, a dragged
  length becoming the next proposal, single-click insertion preserving it, the ghost for Draw and
  Paint, no ghost for Select/Erase or over a committed note, no model/history change on hover, no
  ghost during a gesture, left-edge and right-edge resizing with the opposite edge fixed, unchanged
  proposal after resizing, both resize cursors, both visible handles, the new/open reset to the seed,
  and the named length readout following Snap/Durata when representable.
- `Tests/ProjectSessionTests.cpp` covers grouped left-edge resizing, its minimum-duration/bounds
  clamp, non-finite input and one-step undo.
- `UI/ComposerStyleKit/Tests/StyleTests.cpp` covers the new ghost state and keeps every note state
  pixel-distinct; `UI/DESIGN.md`, the Impeccable sidecar and `UI/ComposerStyleKit/VALIDATION.md`
  record the two-ended primary handle and the ghost.

Not claimed: native GUI gestures, VoiceOver, listening, Release and Windows. The composer's GUI
acceptance of these three behaviours remains separate evidence.
