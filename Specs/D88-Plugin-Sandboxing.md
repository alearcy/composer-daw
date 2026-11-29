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

## Evidence

[History and evidence](../Evidence/D88-Plugin-Sandboxing.md).
