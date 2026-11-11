# D55 — Small fixed track meter in the track header

Status: CLOSED 2026-10-30 — user acceptance: "perfetto chiudi task". Extends [D25](D25-Track-Inspector.md) (strip meter) and [UI04](UI04-Track-Identity-And-State.md) (`paintLevelMeter` states).

## Interview (2026-10-30)

- Two thin bars (L/R), fixed width, at the header's right edge; post-fader, peak + hold + clip through the kit painter. Clicking the meter clears a latched clip.
- On every channel header (tracks, buses, FX returns, master, bus-folder rows); not on visual folders.

## Acceptance

- Same -60..+6 dB scale and ballistics as the inspector strip; the header and the strip never steal each other's peaks.
- Visible at silence (outline). The meter always wins: a full-height column fixed at the right edge that stretches with the row; every control sits left of it. Where record/monitor no longer fit left of M/S (tall rows at the 130 px minimum column), they stay reachable from the overflow menu.
- Revision 2026-10-30 (user review): the first version shrank the meter to the name line in tall rows; rejected.
- No model, persistence or command change (display only; clip-clear is a pointer gesture on the meter).

## Implementation

- `ProjectSession::trackMeter(track, reader)`: one Tracktion `LevelMeasurer::Client` per track and reader, each holding a `Plugin::Ptr` so removal is always safe after a track deletion. `MeterBallistics` holds the shared scale and ballistics; `ChannelStrip` now uses it.
- Fix: the clip flag was Tracktion's `getAndClearOverload()`, which reports a pending clear request (true on a client's first read), not an overload; clip is now peak ≥ 0 dBFS. This also removes a false clip flash in the strip on every selection change.
- `Arrangement::Timeline::Controls::HeaderMeter`, polled at 25 Hz by the timeline for visible headers only; repaints only on change.

## Evidence

- Automated (2026-10-30): `ArrangementStateChecks::headerMeters` — one meter per channel header, at the right edge, never intersecting a control; independent readers; shared scale. CommandChecks' no-overlap sweep over widths/heights stays green. Render `d55-header-meters.png`, inspected.
- Not verified: real signal levels, ballistics by eye and clip latching while playing (no audio session in this run); listening/hardware.
