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

## Evidence

[History and evidence](../Evidence/D55-Header-Track-Meter.md).
