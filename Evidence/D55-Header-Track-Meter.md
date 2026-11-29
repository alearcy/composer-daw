# D55 — Small fixed track meter in the track header · evidence

[Specification](../Specs/D55-Header-Track-Meter.md)

## Implementation

- `ProjectSession::trackMeter(track, reader)`: one Tracktion `LevelMeasurer::Client` per track and reader, each holding a `Plugin::Ptr` so removal is always safe after a track deletion. `MeterBallistics` holds the shared scale and ballistics; `ChannelStrip` now uses it.
- Fix: the clip flag was Tracktion's `getAndClearOverload()`, which reports a pending clear request (true on a client's first read), not an overload; clip is now peak ≥ 0 dBFS. This also removes a false clip flash in the strip on every selection change.
- `Arrangement::Timeline::Controls::HeaderMeter`, polled at 25 Hz by the timeline for visible headers only; repaints only on change.

## Evidence

- Automated (2026-10-30): `ArrangementStateChecks::headerMeters` — one meter per channel header, at the right edge, never intersecting a control; independent readers; shared scale. CommandChecks' no-overlap sweep over widths/heights stays green. Render `d55-header-meters.png`, inspected.
- Not verified: real signal levels, ballistics by eye and clip latching while playing (no audio session in this run); listening/hardware.
