# E02 — Probe: ARA 2 through Tracktion with Melodyne · evidence

[Specification](../Specs/E02-ARA-Probe.md)

## Report

The probe README gains an ARA section: revisions, commands, result per criterion, any Tracktion or JUCE
limitation found (threading, model-update ordering, missing content types, licence of the SDK), and a
recommendation for D87: use Tracktion's host as is, wrap it, or replace it.

## Evidence — 2026-11-14

- Automated: `ctest -R TracktionAra` passes (5.7 s) and `TracktionFeasibility` still passes; criteria 1–6
  met with ARA SDK 2.3.0 and Melodyne 5.4.2, no Tracktion or JUCE patch. Details, revisions, commands
  and limits: [probe README](../Research/TracktionProbe/README.md#ara-2-probe-e02--14-november-2026).
- GUI launch: `TracktionAraProbe --gui` starts, opens the audio device and shows the transport window and
  a plugin window. Their content was not inspected (no screen capture permission).
- Manual, by the user on 2026-11-14: criteria 7 and 8 pass — notes visible in Melodyne's editor, a pitch
  drag is audible on playback and the editor follows the transport.
- Recommendation for D87: use Tracktion's ARA host as is. D87 must enable
  both `TRACKTION_ENABLE_ARA` and `JUCE_PLUGINHOST_ARA`, turn clip proxies off for ARA clips
  (`setUsesProxy(false)`), and serve ARA instances from Composer's plugin window.
