# D58 — Sidechain routing

Status: DONE 2026-10-31, accepted by the user.

## Interview (2026-10-31)

- **Sources**: any audio or instrument track (not buses, FX returns or master). Several sources can
  feed one plugin, summed. Each source has its own tap point, pre or post fader.
- **Where**: a thin header bar in our plugin window, above the plugin's editor, holding a
  "Sidechain: <sources> ▾" selector. It appears only on plugins with a sidechain input
  (`Plugin::canSidechain`).
- **Mixer**: an insert slot whose plugin has an active sidechain gets a border in a new sidechain
  accent; its tooltip lists the sources. No cable.
- **Mute/solo**: a muted source, or one silenced by another track's solo, still feeds the sidechain.
- **Edge cases**: a source that would create a cycle is disabled in the selector. Deleting a source
  track removes its link inside the same undo step. A hidden source (D54) keeps feeding.
- **Cubase reference (2026-10-31)**: Cubase 15 sums several sources per plugin, each a send from its
  channel; its plugin header has a sidechain on/off button, and its routing dialog has per-source
  on/off. Both toggles are adopted here.

## Engine

Tracktion takes one source per plugin (`sidechainSourceID`), tapped after the source's chain. For
several sources with per-source tap points, each sidechained plugin owns one hidden summing bus:

- A Tracktion `AudioTrack` tagged as `composerSidechainFor = <plugin itemID>`, output to nothing,
  solo-isolated, never listed by the arrangement, mixer, inspector, track counts, exports or
  visibility presets. Saved with the project.
- Each source feeds it with an `AuxSendPlugin` at 0 dB on a dedicated bus number, placed before the
  source's volume plugin (pre) or after it (post); the send is not shown in the source's sends list.
- The plugin's `sidechainSourceID` points at the summing bus.
- Sidechain input: a plugin may expose several sidechain input buses. The composer picks one per
  plugin (default the first); the stereo sidechain sum is wired to that bus's channels (both to its
  one channel when mono), the track to the main bus. The wires are the model: no extra state.
  Tracktion carries one stereo sidechain signal per plugin, so different sources cannot feed
  different inputs of the same plugin.
- A muted source keeps feeding: its sidechain sends are processed while the track is muted (engine
  behaviour hook), its other sends and its output stay silent.
- Plugin sidechain off clears `sidechainSourceID` and keeps the bus and its sends; on restores it.
- Source off bypasses that source's aux send (`setEnabled(false)`); the link is kept.
- Removing the last source removes the bus and its sends and clears `sidechainSourceID`. Removing
  the plugin or its track does the same.
- Every change is one undo step through the Tracktion undo manager.

## Header and selector

- The header is a kit-styled bar (`UI/DESIGN.md`), the plugin's editor keeps its own size below it.
- Beside the selector, a sidechain power button turns the plugin's sidechain on or off; it is
  disabled while there is no source.
- The selector menu lists the eligible tracks in arrangement order: a tick for a linked source, a
  Pre/Post toggle and an on/off toggle per linked row, "None" to clear everything. Cycle-making
  tracks and the plugin's own track are disabled.
- When the plugin has more than one sidechain input bus, an "Input" submenu in the selector lists
  them by name, the current one ticked.
- Commands (registry, Commands search, assignable keystroke), for the frontmost sidechain-capable
  plugin window, unavailable otherwise: "Plugin: Sidechain sources…" opens the selector;
  "Plugin: Toggle sidechain" turns it on or off.
- The insert border shows only while the sidechain is on with at least one enabled source.

## Out of scope

Sidechain from buses, FX returns or master; different sources on different inputs of one plugin;
manual channel wiring; sidechain level or filter; a cable in the mixer.

## Acceptance

- Automatic: add two sources (pre and post) → one hidden bus, two aux sends at the right position,
  `sidechainSourceID` on the bus; remove both → bus and sends gone; undo/redo for each step; deleting
  a source track drops its link and undo restores it; plugin sidechain off/on keeps the bus and
  restores `sidechainSourceID`; source off bypasses only its send; choosing the second input of a
  two-input plugin rewires the sum to it; cycle detection rejects A→B→A;
  hidden bus absent from `mixerLayout()`, arrangement and track counts; muted source still feeds;
  save/reopen keeps the links and both toggles; both commands registered and counted.
- GUI: header on a sidechain-capable plugin only, power button, selector ticks, Pre/Post and
  source on/off, insert border and tooltip.
- Listening: a compressor on strings ducks under a kick; not verified until heard.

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

