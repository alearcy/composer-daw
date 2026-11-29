# D60 — Monitor FX · evidence

[Specification](../Specs/D60-Monitor-FX.md)

## Evidence (2026-10-31)

- Automatic: `Tests/MonitorFxChecks.h` (Transport suite, hosted 4-output software device, ×4 gain
  fixture with 480 samples of latency in `Tests/MonitorGainEffect.h`): starts off; off plays 1-2
  only; on feeds 1-2 and 3-4; a chain on 1-2 processes only 1-2; slot bypass dry; latency 480, MIDI
  −10 ms, playhead display −0.02 beat; master on 3-4 still feeds 1-2 through its chain; render
  bit-identical; drag order; names, bypass, plugin state and on/off survive a new session; a 2-output
  device shows 3-4 unavailable and the 4-output device restores it.
  `ArrangementStateChecks::monitorFxPanel`: MONITOR and glyph right-aligned, off by default, the
  glyph turns Monitor on and lights MONITOR, dock exclusive with the playlist, rename with Tab and
  Enter, drop gap reorders, live binding in the tooltip, history untouched; render
  `d60-monitor-fx-panel.png` inspected. Full CTest 5/5. App launched.
- Not verified: metronome, audition and input monitoring through the chain (by construction);
  real VST3/AU plugins and their windows by hand; drag and rename by hand; listening; hardware.
