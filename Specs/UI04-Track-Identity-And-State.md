# UI04 — Track identity, selection and meter states

## Scope

Fix the state and identity defects found in the ComposerStyleKit review:

- **Palette separation.** Replace the nine track colours with a set whose minimum pairwise CIELAB distance is 19.4 (was 5.3 between ochre and brass). Every colour keeps a ≥ 4.9:1 label and ≥ 2.6:1 visibility against the timeline canvas. New set: peacock `#2E7D6E`, ochre `#A8703A`, slate blue `#4A6BA8`, lavender `#8B6FA8`, sage `#5E8F62`, oxblood `#A83C2C`, steel blue `#6E9AB8`, brass `#8F8A34`, dusty rose `#B06A7C`.
- **Meter states.** `LevelMeterState { peak, hold, clipped }` plus a `paintLevelMeter` overload; the host keeps ballistics and dB conversion. The single-threshold peak-only meter is kept as a thin wrapper and now reports clipping explicitly.
- **Selection overlays.** `paintRangeOverlay` for arrangement range/marquee selection: translucent accent tint plus a 1-pixel edge, never a foreign selection hue.
- **Group rails.** `paintGroupRail`: a 2-pixel left rule for folder children in the mixer, which the design contract promised but no painter produced.
- **Folder preview aggregation.** `paintFolderPreview(..., childCount, maxRows)` merges child rows into bands when a folder has more children than readable rows.

## Invariants

- Track colour remains the only identity carrier for parts, notes, velocity and previews; the accent stays a control colour.
- The kit paints; it does not compute ballistics, hold timing or selection state.
- Folder previews stay clipped to their stripe and derived from real part beats.

## Validation

2026-10-26: kit 1.2.0. `rtk ctest --test-dir build-style-kit` 1/1 passed with new checks for the CIELAB separation floor, per-colour canvas contrast, clip segment and hold tick pixels, rail width, overlay containment and band merging. Portable tokens, the design contract and the Impeccable sidecar were updated together. Native preview re-rendered and inspected with the new palette.

Not claimed: meter ballistics, hold timing or audio metering behavior; audible/listening acceptance; track-colour assignment in the app (owned by D22 and UI05).
