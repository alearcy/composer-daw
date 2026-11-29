# D58 — Sidechain routing · evidence

[Specification](../Specs/D58-Sidechain-Routing.md)

## Implementation

- `sidechain::property` (`TrackRouting.h`) tags the hidden bus and the feeding aux sends with the
  plugin's item ID. `channelTracks()` (`ProjectSession.h`) is every composer channel list: all audio
  tracks minus tagged buses. Only aux-bus allocation and MIDI import see raw Tracktion tracks.
- `ProjectSession`: `sidechainSources`, `setSidechainSource`, `clearSidechain`, `sidechainOn` /
  `setSidechainOn`, `sidechainInputs` / `setSidechainInput` (wires), `effectSidechainSources`,
  `pruneSidechains` (after track, insert and instrument removal). The bus is muted, added after the
  master and fed through a return on its own aux bus; FX returns are now numbered among FX returns.
- Mute: each feed names its own track as sidechain source, so Tracktion processes the muted source;
  `EditorBehaviour::shouldProcessAuxSendWhenTrackIsMuted` lets only tagged feeds through.
- Window: `HeaderedEditor` puts the host header above the editor; `pluginWindowHeader` is the host
  hook, `SidechainHeader` (`Source/SidechainHeader.h`) the bar. Commands `pluginSidechainSources` and
  `pluginSidechainToggle` target `SidechainHeader::front()`.
- Kit 1.7.0: `colours::sidechain` (#A98BD0) and `setSidechainOutline`; the mixer insert slot uses it
  and its signature includes the active sources.

## Evidence

- Automated (2026-10-31): `SidechainChecks` (model and interface) green inside ProjectSessionTests;
  CommandChecks counts 209; Transport and PlaybackStartup green; ComposerStyleTests green (tokens).
- Graphify audit (2026-10-31, after the build): every track deletion goes through
  `deleteTracksInTransaction` (folder conversion and folder delete included), every plugin removal
  runs `pruneSidechains`, raw Tracktion track lists remain only where intended. Fixed: `findAuxSend`
  could reach a sidechain feed by bus number; it now skips tagged feeds (checked).
- GUI launch: the app starts and stays up. Gestures by hand (real plugin window, menu): verified by the user.
- Listening: verified by the user. Hardware: not separately recorded.
