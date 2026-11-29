# D24 — Audio input

Status: DONE 2026-10-25 — user acceptance: "chiudi D24". D24 covered audio input selection and explicit monitoring only; audio recording/takes stay in D05. Depends on D07/D08/D17/D19.

## Confirmed scope

The user confirmed that audio recording/takes belong to a separate future task. D24 implements only ordinary DAW audio input selection and explicit monitoring. D05 is not an implicit recording specification.

- Configure enabled interface input channels globally; choose None, mono or a stereo pair per hybrid track, independently of MIDI input and audio output.
- Explicit, default-off audio monitoring. No automatic arming or audio recording. Changing the selected source resets audio monitoring off in the same undo transaction.
- VirtualExternal retains ownership of its MIDI/audio return; no plugin port/channel settings are read or changed. Enabling DAW monitoring warns against selecting that same return or duplicating interface direct monitoring, and against feedback. (Changed 2026-11-15, D106 acceptance: at the composer's request the confirmation dialog is gone; the warning lives in the monitoring command's description.)
- Tracktion owns musical state/history and native input destinations. New actions use the shared command registry, searchable Actions/Commands and assignable keystrokes. Older schema-1/2 projects remain readable.

## Manual completion procedure

1. Open **Audio settings**, select the intended interface and enable needed input/output channels. Check macOS Microphone permission. Do not route speakers back into a live microphone.
2. Open track **... → Configure Audio Input Groups** if mono/stereo grouping needs adjustment; choose a mono source on one track and a stereo pair on another via **Choose Track Audio Input**. Choose separate audio output pairs. Confirm silence before enabling monitoring.
3. Use headphones/isolated sources. Enable **Audio Input Monitoring** on one track, accept the warning, then the other. Verify channel/output isolation, On/Off, None, Cancel and undo/redo. Do not enable the DAW route for the return already supplied by VirtualExternal or interface direct monitoring.
4. Save/reopen; disable/re-enable channels, change device and unplug/reconnect it. Confirm unavailable sources remain named/unconnected rather than substituting another input. Test permission denial/recovery separately.
5. Confirm MIDI recording and MIDI monitoring still work independently, VirtualExternal remains plugin-owned, and no audio take is created. Check command search, shortcut reassignment and native text editing.

## Later decisions

Decisions taken during feedback. Where they differ from the text above, they win.

- A partly enabled stereo pair splits into mono inputs, without enabling neighbours or monitoring.
- The track **In** menu has separate MIDI and audio sections, with audio None and the input-selection action.
- Audio settings (resizable, 660 × 600, minimum 560 × 460) add **Select All Inputs** / **Select All Outputs**, two unassigned remappable commands; each changes only its side's channel mask.
- Enabling audio monitoring asks no confirmation (removed 2026-11-15, D106).

## Evidence

[History and evidence](../Evidence/D24-Audio-Input.md).
