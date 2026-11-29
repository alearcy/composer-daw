# D09 — CLAP instruments

Status: DEFERRED — user decision, 2026-10-25: wait until a suitable hosting adapter is available. Depends on D08. Stop after D09.

## Scope and acceptance

Host installed CLAP instruments through the same track, plugin-selection/editor, playback and persistence workflow as VST3/AU. CLAP is required (the user's "CLAPS" refers to the CLAP format).

The matched JUCE checkout has native VST3/AU host implementations, but no CLAP host format. Evaluate a maintained CLAP hosting adapter against JUCE AudioPluginFormat/Tracktion before adding a dependency; plugin-building wrappers alone do not provide hosting. Document compatibility/licensing and the smallest integration that preserves engine ownership. Do not patch global JUCE or promise compatibility from a compile flag.

Verify discovery, loading, editor lifetime, note/tempo processing, state restoration and missing-plugin recovery with an actual CLAP instrument. Rerun VST3/AU routing and persistence checks. Record automated proof, GUI, listening and physical output separately. No audio editing or unrelated CLAP extensions unless required by the tested instrument.

## Integration boundary and restart conditions

Keep Tracktion ExternalPlugin, its plugin chain, routing, history and opaque project state as the owners. A future adapter must implement JUCE AudioPluginFormat and work with the matched local dependencies without editing global JUCE. Register it both in the session format manager and the out-of-process scanner: Tracktion's current scan child constructs its own default-only format manager, so adding a format only in ProjectSession would not enable discovery. Extend the existing instrument format filters in `ProjectSession::instruments()` and `loadInstrument()` only once the actual host is available.

Resume when a suitable adapter is available, then pin its source and licenses and validate normalized parameters, negotiated MIDI/note dialects, bounded event handling, lifecycle/thread ownership, tempo and processing. Complete the existing D09 acceptance checks and rerun VST3/AU regressions before marking DONE. Do not enable a nominal CLAP option or bypass the format guard without a working host.

## Evidence

[History and evidence](../Evidence/D09-CLAP-Instruments.md).
