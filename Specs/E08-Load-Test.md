# E08 — Probe: load test with many virtual instruments

Status: approved 2026-12-07; local acceptance met 2026-12-07, CI run pending. History: [Evidence/E08-Load-Test.md](../Evidence/E08-Load-Test.md).

Builds on the existing UI measure (`Tests/UIPerformanceChecks.h`, `--ui-performance` and
`--ui-performance-project`), the in-test hosted instrument pattern (`StripTestInstrument`, injected through
`PluginManager::createPluginInstance`), [D38](D38-Latency-Compensation.md), [D108](D108-Session-Recovery.md)
and [D111](D111-Project-Tabs.md). Gates [D114](../TASKS.md) (instrument host): the numbers taken here are the
baseline the host is measured against.

## Goal

Know, with numbers, whether Clef stays fluid with the composer's sessions (about 100 tracks, one sampler instance
per track) and usable up to Tracktion's limit of 400 tracks (`EditLimits::maxNumTracks`, kept by the composer
on 2026-12-07; every track of the Edit counts, so about 380 composer tracks): audio without dropouts, editing and scrolling without stalls, opening
and saving in seconds. Find the bottlenecks before the instrument host changes the audio graph.

## Scope

A probe: it measures and reports. It changes no user-facing behaviour, adds no command or UI and no project schema
change. A bottleneck found here is not fixed here: each becomes its own task in `TASKS.md` or, if the composer
postpones it, an entry in `TECH_DEBT.md`.

## Reference machine

Mac mini M4 Pro, 24 GB RAM, Audient EVO 16 at 48 kHz / 24 bit, buffer 256 samples (budget 5.33 ms per block).

## Load instrument

A synthetic instrument hosted like a real plugin (in-test `juce::AudioPluginInstance`, same injection as
`StripTestInstrument`), so tracks, PDC, freeze and the mixer treat it as any VST3 instrument:

- plays real voices from incoming MIDI (deterministic oscillator DSP), so the output is audible and checkable;
- a CPU cost per block and a memory footprint set per instance (allocated and touched in `prepareToPlay`, never in
  the callback), with a default calibrated to an orchestral sampler voice load;
- disk streaming of samples is not simulated: only the real template covers it.

## Generated project

Built by the probe at 100, 250 and 380 tracks: one load instrument per track, folders by section, a
3-minute cue with dense orchestral MIDI (notes, CC1 and CC11 curves), volume automation on every track, tempo and
meter changes, markers and chords. Same content at every scale.

## Measures

Each printed per scale as median, 99th percentile and maximum, with the budget it is compared to.

1. **Audio graph**: time to process each 256-sample block of the generated project, playing with automation, against
   5.33 ms; count of blocks over budget; Tracktion's CPU usage; latency compensation in place.
2. **Load and save**: open time (to first playable state), save time, D108 recovery checkpoint time and how long it
   holds the message thread, memory after open.
3. **Tab switch**: releasing and rebuilding the playback graph when a 100-track project comes to the front.
4. **UI frame time** against 16 ms, with the full project open: vertical and horizontal arrangement scroll, zoom,
   playhead repaint while playing, piano roll note drag and draw, mixer open and scroll, moving an audio part and
   undoing it, track creation in a large project.
5. **Recording**: MIDI recording while every instrument plays (blocks over budget, missed input).

## Real template (local)

The same audio, load and UI measures on a project the composer chooses, built with the real libraries (Kontakt,
Spitfire, SINE, Opus). The path is given at run time and the project is never committed. It opens the real device
(EVO 16, 48 kHz, 256), plays 10 minutes, and reads the device's dropout count, Tracktion's CPU usage and memory.
Labelled `needs-plugins` (the runner has no third-party instruments; recorded in
[P01](P01-macOS-CI.md)).

## Thresholds

- **Fluid** (100 tracks and the real template): no dropout in 10 minutes of playback; UI steps within 16 ms; open
  and save within a few seconds (the exact figure is set from the first measure and written here).
- **Usable** (380 tracks): playback with no sustained dropouts at buffer 256; UI steps without stalls the composer
  notices; open and save completing.

## CI

The generated project runs in CI at 100 tracks with a shortened playback (30 s) and 1 MB per instrument: numbers
are printed, never compared, because runner timings are unreliable. It fails only on certain errors: a crash, a load or save
that does not finish, silent output. The larger scales, the full 10-minute runs and the real template run locally. Building the 380-track project takes
longer than a CI run while every selection and edit rebuilds the playback graph (Evidence); the 380 scale joins CI
once that is fixed.

## Acceptance

Evidence kept separate by kind:

- Automated: the CI check above green; the local runs at all three scales completed on the reference machine.
- Real template and listening: not part of the acceptance. The composer has no Clef project yet (2026-12-07); the
  `LoadTemplate` run stays available for when one exists, and problems met in real use come back as fixes.
- Report in the evidence file: numbers per scale against the thresholds, the bottlenecks found (with profiler
  samples), and for each one a proposed task or `TECH_DEBT.md` entry, decided with the composer.
