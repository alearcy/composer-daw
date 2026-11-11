# D09 — CLAP instruments

Status: DEFERRED — user decision, 2026-10-25: wait until a suitable hosting adapter is available. Depends on D08. Stop after D09.

## Scope and acceptance

Host installed CLAP instruments through the same track, plugin-selection/editor, playback and persistence workflow as VST3/AU. CLAP is required (the user's "CLAPS" refers to the CLAP format).

The matched JUCE checkout has native VST3/AU host implementations, but no CLAP host format. Evaluate a maintained CLAP hosting adapter against JUCE AudioPluginFormat/Tracktion before adding a dependency; plugin-building wrappers alone do not provide hosting. Document compatibility/licensing and the smallest integration that preserves engine ownership. Do not patch global JUCE or promise compatibility from a compile flag.

Verify discovery, loading, editor lifetime, note/tempo processing, state restoration and missing-plugin recovery with an actual CLAP instrument. Rerun VST3/AU routing and persistence checks. Record automated proof, GUI, listening and physical output separately. No audio editing or unrelated CLAP extensions unless required by the tested instrument.

## Adapter evaluation — 2026-10-25

No host adapter was integrated, no runtime/build configuration was changed, and CLAP support is not implemented. The user chose to defer D09 rather than maintain a project-local adapter. D10 still depends on D09; deferral does not satisfy that dependency.

Candidates checked:

| Candidate | License | Result |
| --- | --- | --- |
| [jatinchowdhury18/juce_clap_hosting](https://github.com/jatinchowdhury18/juce_clap_hosting) | MIT | Correct JUCE AudioPluginFormat integration shape, but last upstream push reported by GitHub is 2022-10-06. README calls it super-alpha and lists MIDI, state and GUI support as unfinished. Unsuitable for this task. |
| [areadenialgames fork, pinned revision](https://github.com/areadenialgames/juce_clap_hosting/tree/6730a4e7f574ddbfe093194347fd2094cd988e3b) | MIT | More recent implementation includes MIDI, transport, state and native editors, despite its stale README. Source review found blockers below. Not adopted. |
| [free-audio/clap-juce-extensions](https://github.com/free-audio/clap-juce-extensions) | MIT | Plugin-building wrapper. README explicitly excludes JUCE-based CLAP hosting. |
| [free-audio/clap-wrapper](https://github.com/free-audio/clap-wrapper) | MIT; underlying SDK licenses also apply | Maintained CLAP host implementation projecting plugins into VST3/AU/standalone formats. Not a JUCE AudioPluginFormat adapter for discovering and hosting installed CLAP instruments directly. Per-plugin wrapping would change the requested workflow. |

The newer fork's `format_types/CLAPPluginFormat.cpp` has these concrete blockers, also identified by targeted `dsp-engineer` source validation:

- Lines 461–510 pass raw CLAP parameter values through JUCE's normalized 0–1 parameter interface, including defaults and text conversion. The same raw-value problem reaches outgoing host notifications. Generic controls and parameter handling can therefore change the wrong value.
- Lines 973–1028 emit CLAP note events unconditionally while `detectMidiCapabilities()` only checks port count/features. It does not negotiate the input port's supported dialect; MIDI-only instruments can receive unsupported note events.
- The callback uses growing helper event lists and reducing parameter queues. The helpers use allocation-capable event insertion and unordered-map insertion/clearing, so parameter traffic can allocate/free on the audio thread. Warmup does not establish bounded processing.
- Lifecycle prerequisite: `activate/deactivate` require the main thread, but the adapter anticipates non-main `prepareToPlay()` callers without marshaling activation. Establish the actual Tracktion call thread and correct lifecycle ownership before integration. Main-thread `start_processing/stop_processing` alone is not a defect: CLAP allows an exclusively assigned symbolic audio thread.

Helper behavior was checked against `free-audio/clap-helpers` revision `a380c978f429103e08afc1d17e9efbf3e3c96ee2`; the candidate does not pin its SDK/helper versions. CLAP lifecycle contracts were checked against `free-audio/clap` revision `a47f6badb49d948fd009998f28309cdab78979c9`. The fork targets JUCE 8; compatibility with the project's JUCE 9.0.5 has not been compiled or established. Its scratch-buffer lock ordering warrants investigation, but no actual Tracktion race was demonstrated and none is claimed here. A permissive license alone does not establish technical suitability; the project's existing JUCE/Tracktion licensing remains separate.

## Integration boundary and restart conditions

Keep Tracktion ExternalPlugin, its plugin chain, routing, history and opaque project state as the owners. A future adapter must implement JUCE AudioPluginFormat and work with the matched local dependencies without editing global JUCE. Register it both in the session format manager and the out-of-process scanner: Tracktion's current scan child constructs its own default-only format manager, so adding a format only in ProjectSession would not enable discovery. Extend the existing instrument format filters in `ProjectSession::instruments()` and `loadInstrument()` only once the actual host is available.

Resume when a suitable adapter is available, then pin its source and licenses and validate normalized parameters, negotiated MIDI/note dialects, bounded event handling, lifecycle/thread ownership, tempo and processing. Complete the existing D09 acceptance checks and rerun VST3/AU regressions before marking DONE. Do not enable a nominal CLAP option or bypass the format guard without a working host.

## Evidence and limits

- Discovery preparation: filesystem inspection found `/Library/Audio/Plug-Ins/CLAP/u-he/Zebra2.clap` and `ZebraHZ.clap`, plus FabFilter effects. This proves installed bundles only, not successful host discovery/loading.
- Source investigation: Graphify ownership lookup and health report, local caller/scan-path inspection, GitHub candidate metadata/source, and targeted DSP-agent review. The existing graph predates the downloaded candidate and is only a location aid.
- Build/automatic tests: not run; this iteration changes documentation only and adds no adapter dependency. A candidate archive was inspected under ignored `.dependencies/`; it is not linked or required by the project.
- GUI/editor gestures, actual CLAP note/tempo processing, state restoration, missing-plugin recovery, listening and physical output: not tested. VST3/AU runtime checks were not repeated.
- Stop after this deferral; no D11 or other roadmap task started.
