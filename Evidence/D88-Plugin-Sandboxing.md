# D88 — Plugin quarantine and sandboxing · evidence

[Specification](../Specs/D88-Plugin-Sandboxing.md)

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
