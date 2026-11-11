# D88 — Plugin quarantine and sandboxing

## Status

Requested and interviewed 2026-11-11. Spec approved by the user 2026-11-11 ("Approvo, fai il mockup"). Done 2026-11-12 (GUI
acceptance by the user). Mockup
approved 2026-11-11 ("Variante A"): [Plugin Quarantine (D88)](https://claude.ai/artifact/5W86cB31xSVHVKFFW5Q2UE),
three boards (slot states, open notice, Settings list). Variant A is the slot treatment: `field` body, 1.5-pixel
`danger` outline, warning glyph, `danger` label; variant B on the board is rejected (Claude Design, required
before any UI code). Builds on [D08](D08-Hybrid-Instruments.md) (hosted plugins, the "missing" state),
[D59](D59-FX-Composer.md) (rack nodes) and [D97](D97-Startup-Session.md) (the startup crash guard).

## Goal

A plugin that fails, is corrupt or brings the app down must not damage the project. The plugin is quarantined, its
slot keeps everything it held, and the slot is recognisable as damaged at a glance.

## Decisions from the interview

- **ARA 2 must stay possible** ([D87](../TASKS.md)). ARA needs the plugin inside the host process, so in-process
  hosting stays the default and the quarantine layer does not depend on how a plugin is hosted. ARA plugins are
  never eligible for isolated hosting.
- **Isolation was to be chosen per plugin**, not applied to all; isolation itself was later excluded (see Stage B).
- **Quarantine is global per computer**: a quarantined plugin stays unloaded in every project until released.
- **State is always preserved**; an effect passes audio through, an instrument is silent.
- **Indicator** on the rack/inspector slot and the mixer strip slot, plus a notice when a project opens. No track
  header badge.

## Stage A — Quarantine (in-process, no probe needed)

1. **Identity.** A plugin is identified by its JUCE description identifier (format + file/identifier + uid), the
   same string Tracktion passes to `EngineBehaviour::isPluginDisabled`.
2. **Quarantine list.** Stored per computer in the app properties, never in `.composer` (no schema bump). Each entry
   holds the identifier, display name, format, reason and date.
3. **Entering quarantine.**
   - *Load failure*: the plugin file exists but instantiation or state restore reports an error. A plugin whose file
     is absent stays "missing" as today and is not quarantined.
   - *Load guard*: a marker naming the plugin is written to disk before each instantiation and cleared after it. A
     marker found at launch means the app died while loading that plugin; it is quarantined before any project
     opens, and the D97 guard no longer needs to refuse the whole session for that reason.
   - *Manual*: the user quarantines a plugin from a slot.
4. **A quarantined slot.** `EngineBehaviour::shouldLoadPlugin` refuses the instance. The slot keeps its plugin
   state, parameters' automation, routing, sidechain tags, rack position and exposed macros untouched, and saves
   them back byte-equivalent. An effect is pass-through, an instrument outputs silence, reported latency is zero and
   PDC is recomputed. Opening its editor shows the reason instead of a window.
5. **Leaving quarantine.**
   - *Retry* (slot): load this plugin once under the load guard; success releases it everywhere, failure keeps it.
   - *Release* (list): remove the plugin from quarantine; open projects reload its slots.
   - Both keep the stored state. Transport is not stopped by either beyond the graph rebuild a plugin insert causes.
6. **Commands.** `Quarantine plugin`, `Retry quarantined plugin`, `Release plugin from quarantine` and
   `Show quarantined plugins` go through the command registry, appear in Actions and Commands search, accept a
   user keystroke and are available only where they apply (D17).
7. **Indicator.** A quarantined slot uses a danger treatment distinct from "missing" and from bypass, with the
   reason in its tooltip, in the rack/inspector and on the mixer strip. Opening a project with quarantined plugins
   lists them once (plugin, place, reason) in a panel over the workspace, as drawn on the board; the status row keeps
   a one-line form, which is also the only report when a plugin is quarantined in an open project. The quarantine list
   lives in the Settings window. Exact visuals come from the approved mockup and land in `UI/Library/`.
8. **Not covered by Stage A.** A crash during playback or inside the plugin editor still closes the app; nothing
   attributes it to a plugin. The document on disk is not touched by a crash, so the saved project stays intact.

## Stage B — Isolated hosting (excluded)

Excluded by the user on 2026-11-12 ("escludiamo stadio B"): D88 is the in-process quarantine of stage A only. Hosting
a plugin in a child process, so that a crash during playback or in its editor leaves the DAW running, is not part of
this task; it would need its own request, the E03 probe and a spec that keeps ARA plugins in process.

## Safety

- The load-guard marker is written on the loading thread, never on the audio callback. Quarantine changes reach
  the audio graph only through Tracktion's normal graph rebuild.

## Acceptance

- `Tests/ProjectSessionTests.cpp`: a plugin that fails to load is quarantined; a leftover load marker quarantines
  the plugin at the next launch; a project with a quarantined effect and instrument opens, plays (effect
  pass-through, instrument silent), saves and reopens with plugin state, automation, routing and rack layout
  unchanged; Retry and Release restore the instance with its state; the list is global across two documents;
  a missing plugin is not quarantined.
- Commands are registered, searchable and rebindable.
- Real-component snapshot compared with the approved mockup for the rack slot, the mixer slot and the open notice.
- GUI run by hand: quarantine, retry and release a real installed plugin.


## Implementation notes (stage A)

- `Source/PluginQuarantine.*` holds the list (application settings, key `quarantinedPlugins`) and the guard (marker
  `PluginLoadGuard` in the app cache folder). `EditorBehaviour` reports a quarantined plugin through Tracktion's
  `isPluginDisabled`, writes the marker in `shouldLoadPlugin` and records a created instance in
  `doAdditionalInitialisation`. The marker is removed two message-thread hops later, so it outlives the instance's
  creation and its state restore; a load that created nothing is then quarantined.
- A plugin whose file path no longer exists stays "missing". An Audio Unit has no path, so an uninstalled one that
  is still in the scan list is quarantined as "Failed to load" rather than shown missing.
- Plugins created asynchronously in their own process (AUv3) are not guarded.
- Monitor FX chains refuse a quarantined plugin; their own loads are not under the guard.
- Unloading by hand works around Tracktion: `forceFullReinitialise` dereferences the instance of a plugin it once
  prepared, so `quarantinePlugin` frees the playback context, removes the instances and re-initialises the plugins
  without one before the graph is rebuilt. `.dependencies/tracktion_engine` is untouched.
- Retry needs a slot of the plugin in the open project (its instance is created under the guard); without one the
  command says so and Release remains.
- The command target is the slot or rack node whose menu was opened last on the selected track, the Settings
  list's selection, else the selected track's Plugin slot or (Retry, Release) its first quarantined insert.
- Differences from the board, both named in `UI/Library`: slot labels stay centred like every slot (the board drew
  them left-aligned); a rack node shows the warning glyph in its badge, not before its name.
- New kit pieces: `Icon::warning`, `setQuarantineMark`. Command IDs are appended to the enum (persisted IDs).

## Evidence

2026-11-12, stage A.

- Automated, `rtk proxy build-tracktion-matched/ProjectSessionTests_artefacts/Debug/ProjectSessionTests --quarantine`
  (`Tests/QuarantineChecks.h`, ctest `Quarantine`): passed. With fake hosted plugins on Tracktion's software device:
  failed load quarantined and reported once; missing plugin not quarantined; marker removed after loads; failed
  retry keeps the entry; quarantine by hand; effect pass-through and silent instrument measured at the device
  output; release restores the instrument; save, new launch, reopen: slots still quarantined, saved `PLUGIN`
  elements identical across two saves, release restores the plugin's own state (gain 2.0), retry that loads
  releases; a leftover marker quarantines its plugin at launch and frees the D97 startup mark. In the real window:
  the four commands registered and context-enabled, slot mark and disabled power in the channel strip and mixer
  strip, quarantined slot opens no editor, the open notice lists the slot with its place, Return closes it, the
  Settings list selects, releases and shows its empty state.
- Full suites after the change: `rtk proxy ctest` in `build-tracktion-matched`, 10 of 10 passed (the registered
  command count in `Tests/CommandChecks.h` went from 381 to 385); `rtk proxy ctest` in `build-style-kit`, 1 of 1
  passed. All targets, the app included, build.
- Real-component snapshots compared with the approved board by the agent: `UI/Library/snapshots/quarantine-slot.png`,
  `quarantine-mixer-slot.png`, `quarantine-notice.png`, `quarantine-list.png`. They match variant A apart from the
  two named differences. The rack node was not rendered.
- GUI by hand, 2026-11-12: the user ran the steps in `TEST_GUI.md` in the app and confirmed them ("fatto test GUI,
  tutto corretto"). Acceptance met; the task is closed.
- Not verified by the agent: any real third-party plugin, a real
  plugin crash during load (only the leftover marker is simulated), listening, the rack node's look and its
  pass-through inside a rack graph, automation of a quarantined slot across save and reopen.
- Known risks: `quarantinePlugin` flushes plugin state through the undo manager, so quarantining by hand may add an
  entry to the project history; a transient failure (licence dongle absent) quarantines the plugin until Retry or
  Release.

