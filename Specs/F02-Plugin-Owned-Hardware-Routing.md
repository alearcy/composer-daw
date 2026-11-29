# F02 — Plugin-owned hardware routing

## Scope

Hardware instruments use the already-installed VirtualExternal instrument in FX slot 1, like any hosted VI. The plugin owns MIDI output and audio-return selection. Do not add an External Instrument configuration, DAW audio-input selector, plugin-specific state translation, or additional FX slots.

Track MIDI input, record enable, manual MIDI monitoring and audio output remain. Monitoring controls keyboard MIDI forwarding, not plugin audio-return gain. No audio graph, DSP, latency/PDC or plugin code was changed.

## Manual acceptance

1. Relaunch the rebuilt app after saving any open work. Confirm no external-MIDI destination action in track overflow, Commands or Keyboard.
2. Load VirtualExternal in FX 1; open its editor and select hardware MIDI port/channel and audio-return device/input. Choose the track audio output.
3. With Live off, play a MIDI part and hear the hardware return. With Live on and a keyboard input selected, play the keyboard. Confirm no doubled monitoring.
4. Save/reopen and verify plugin routing is restored. Test a legacy project: retain its route before migration, load VirtualExternal explicitly, then Undo/Redo. Configure the plugin manually; migration does not copy hardware settings.

## Evidence

[History and evidence](../Evidence/F02-Plugin-Owned-Hardware-Routing.md).
