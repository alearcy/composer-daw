# UI04 — Track identity, selection and meter states · evidence

[Specification](../Specs/UI04-Track-Identity-And-State.md)

## Validation

2026-10-26: kit 1.2.0. `rtk ctest --test-dir build-style-kit` 1/1 passed with new checks for the CIELAB separation floor, per-colour canvas contrast, clip segment and hold tick pixels, rail width, overlay containment and band merging. Portable tokens, the design contract and the Impeccable sidecar were updated together. Native preview re-rendered and inspected with the new palette.

Not claimed: meter ballistics, hold timing or audio metering behavior; audible/listening acceptance; track-colour assignment in the app (owned by D22 and UI05).
