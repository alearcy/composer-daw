# D63 build record

## Closure — 2026-11-07

COMPLETE AND USER ACCEPTED. After receiving the explicit list of remaining checks, the user confirmed "ho verificato e funziona tutto". This closes D63 functional/manual acceptance, including lanes/UI, playback/chase and loops, persistence/row undo, unsupported upstream plugin rejection, compound Sends/immediate live selection, and the separately accepted skip-first Advance extension. This closure supersedes the historical open/pending states below. Production build and CTest 9/9, plus the final UI/session 2/2 check, remain the recorded automated evidence; no new tests were run for documentation-only tracking changes. Measured hardware timing and allocator profiling are not inferred. D63 is removed from TASKS.md; no next task is started.

## Immediate live selection checkpoint — 2026-11-06

User-authorized correction: physical note/CC/program selectors emit the existing row Sends immediately, without a musical note or running transport. Source/RackPerformanceNodes.h adds a bounded internal setup-only item consumed by the existing expansion and capacity checks. No velocity option, persistence change or new command. Part/known clip sources retain their prior timing and ownership.

- Regression reproduced before the fix: D63Playback failed its keyswitch-alone/stopped-transport assertion.
- `rtk proxy cmake --build build-tracktion-matched --target ProjectSessionTests ComposerDAWApp --parallel 4`: PASS. Final test refinements and other harnesses: `rtk proxy cmake --build build-tracktion-matched --target ProjectSessionTests TransportTests MidiEditingTests TracktionProbe --parallel 4`, PASS.
- Focused D63Playback: PASS 1/1 in 8.74 seconds, including a real stopped-transport PluginNode/Split/outlet/ExternalPlugin receiver path, no musical note, repeated selection, complete setup expansion, no duplicate setup on the next note, held releases, explicit/inherited channel, unchanged clip timing, bypass/empty Sends and capacity failure.
- `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure`: PASS 9/9 in 75.72 seconds. Main-agent review recorded in review.md; dependency checkouts unchanged.
- Physical keyboard/CSS visual response, listening and app restart remain user evidence. No open project or stored instrument state was changed by this correction.

## Silent Staccato investigation — 2026-11-06

User-confirmed file: Examples/Articulations.composer. The beat-12 direction referenced deleted row 1074, while the current connected Staccato row is 1077 with a new owner token. An explicit repaired copy, Examples/Articulations-repaired.composer, changes only that direction's row ID and token; original data and all plugin-state bytes remain intact. No automatic rebinding or production playback change was made. Detailed evidence and original checksum are in the main spec.

Added native editor-to-real-ExternalPlugin regression for `F0 → F0,CC1:10 → F0`, merged outputs, missing-row suppression and explicit repair recovery. ProjectSessionTests build passed. Focused D63Directions/D63Playback/D63Lanes CTest passed 3/3 in 10.57 seconds. The receiver is a test processor; CSS listening and acceptance of the repaired copy remain user evidence.

## Compound Sends checkpoint — 2026-11-06

The user approved the interviewed addendum. Main-agent-only implementation extends the existing Sends property with notes, CC, optional Sends-only CH and PR bank/program entries; velocity syntax is excluded. See the main spec and review.md for semantics, paths and ownership review. Existing legacy packed/XML values, presets, row removal and document history are preserved.

- `rtk proxy cmake --build build-tracktion-matched --target ProjectSessionTests ComposerDAWApp TransportTests MidiEditingTests TracktionProbe --parallel 4`: PASS. Final accessible-description refinement: rebuild ProjectSessionTests and ComposerDAWApp, PASS.
- `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure`: PASS 9/9 in 75.85 seconds. New compound checks run in D63Playback and D63Lanes; original-attack and Advance tests also exercise the compound setup.
- `rtk proxy build-tracktion-matched/ProjectSessionTests_artefacts/Debug/ProjectSessionTests --d63-lanes /Users/arcy/Documents/ChatGPT/DAW/Specs/Assets/D63`: PASS after the final accessibility refinement; real compound-node PNG inspected. Complete text, visible rejection, accessible grammar and the 16-entry maximum are checked.
- Main-agent high-reasoning review corrected legacy XML numeric interpretation, initialized the publication fallback before concurrency, and counted expanded setup after owned-release cleanup. A stress check processes 2,000 blocks concurrently with 200 full configuration writes without mixed messages.
- Tracktion and JUCE submodule Git status are empty. User library/listening, physical MIDI timing, VoiceOver and allocator instrumentation are not claimed. Existing harness assertions/CoreMIDI diagnostics/deprecation warnings remain visible. D63 stays open for remaining user acceptance; no next task was started.

## Latest implementation checkpoint — 2026-11-06

This section supersedes historical TODO/diagnostic states below; they are retained as execution history, not a second product plan.

- B1/B2 data and lifecycle gates are implemented. B3 native graph integration and B4 piano-roll commands/gestures are implemented. B5 automated verification and main-agent review passed; user runtime acceptance remains outstanding.
- The user approved blocking unsupported external MIDI processing before the Split, preserving directions/routing. Shared model topology inspection rejects transport start before device work; the graph blocks directed clip events before the opaque boundary and a callback guard covers boundary changes. Instruments after the Split and disconnected branches are supported. Failures use the existing English status path.
- Playback snapshots are graph-owned. Callbacks use numeric context, bounded routes and preallocated queues; the clip wrapper moves its sole input's MIDI buffer instead of copying heap-backed messages. Directed ownership is retained through original-attack chase, native transforms, generated attacks, bypass, stop and advance queue rebuilds. Error flags are consumed on the message thread.
- UI uses existing kit roles and registry dispatch. Twelve appended actions cover show/fold/focus, insert, row/direction navigation and moving starts/rows. Shared copy/paste/cut/duplicate/delete follow articulation focus. Batch mutations preflight atomically and use one history step. Canceled gestures never enter the model. View-only fold/scroll survives save/reopen.
- Real-component snapshots are under Specs/Assets/D63. Compared with the approved local mockup: locator/band/note ordering, 10-pixel rows, fixed full captions, track-colour spans and selection grammar follow the reference. The existing six-tool toolbar remains; visibility/focus is reached through Actions/Commands rather than the preview's extra toolbar caption. User visual acceptance is still open.
- Corrected pre-existing layout/menu test expectations for the newly occupied band and submenu. Source dependency checkouts are unchanged; the linked-object ABI audit reports 346 objects, 108 generated MIDI payload consumers and zero original consumers.
- Final whole-suite CTest passed 9/9 in 77.17 seconds. The main-agent high-reasoning review is recorded in review.md; no unresolved correctness finding remains in the reviewed native path. GUI launch, manual gestures, listening, hardware timing and allocator instrumentation have not been performed.


## Data/lifecycle review checkpoint — 2026-11-06

- The user requested parent-only implementation to reduce token use. The writing subagent was interrupted; no further delegation is authorized for this task.
- Implemented part-owned schema-3 direction trees and model editing APIs, strict finite XML number parsing, owner UUID identities, unavailable references, exact clone remapping, bounded loop compilation and an O(N log N) conflict sweep. Owner UUIDs are necessary because Tracktion can reuse raw IDs after deletion/reopen; document namespaces were removed as redundant.
- Preflight covers direction edits, part moves/copies/resizes, note-driven growth, splits, welded arrangement operations, configured Active and macro base writers, row removal/count, project/track imports and existing native MIDI scale. Rejected recording merges reuse Tracktion's new ordinary-clip fallback, preserving captured MIDI. No new recording mode or user action was added.
- Parent corrected row removal to use the configured Active base rather than the current macro-modified value.
- `rtk proxy cmake --build build-tracktion-matched --target ProjectSessionTests ComposerDAWApp --parallel 4`: PASS. `rtk proxy ctest --test-dir build-tracktion-matched -R '^(D63Directions|ProjectSession|D63Provenance)$' --output-on-failure`: PASS 3/3 in 36.31 seconds.
- D63Directions covers actual recording fallback, save/reopen and malformed data, foreign-ID collisions, delete/reopen/recreate with actual reused row ID, retained unavailable data, stable undo, row shifts, original state after split, independent copies, native scale and conflict rejection, note growth, welded block copy, exact owner remapping in imported track state and direct/macro configured-base conflict rejection. Track preset export continues to omit clips; the import test explicitly includes a clip fixture.
- These checks do not prove end-to-end direction playback. B1 snapshot binding, B3 multi-note ownership/lifecycle/overflow reporting and B4 UI remain open. No GUI, listening or hardware evidence is claimed.

The ordered product plan remains TASKS.md. PLAN 1 and local mockup revision 1 were approved on 2026-11-06. BUILD resumed B1 after the user reconfirmed that the single-Split/non-conflicting timeline decisions were already approved. No delegation used. B2–B5 remain TODO.

## D63-B1 — Stable data and playback feasibility

- Status: IN_PROGRESS (2026-11-06). Dependencies: approved spec; reviewed local mockup before UI work.
- Ownership: ProjectSession.h/.cpp, ProjectSessionRacks.cpp, RackPerformanceNodes.h, ClipAdvance.h/ClipAdvanceNode.h and the existing Tracktion graph integration as needed.
- Enforce the latest one-Split-per-track invariant across all rack mutation paths, including bypassed/disconnected nodes, duplicate/clipboard/preset insertion and non-destructive imported-state validation. Define stable row references and part-owned direction storage with Tracktion undo. Prove uniquely resolved direction and original-attack context through the existing feed and upstream MIDI transformations.
- Feedback acceptance: disable the occupied track's Articulation Split creation item in the rack context menu. Reject duplication/preset conflicts atomically and show "This track already has an Articulation Split." in the existing bottom-right message log through the shared result/status path. Verify unchanged state, selection and undo history on rejection; no new popup or logging surface.
- Checks: second Split refused atomically on the same track across slots; allowed on another track; no conflicting effective direction spans; original-attack chase; no-direction regression. Inspect thread ownership and preallocated capacity handling. Stop as NEEDS_REPLAN if attack context is not safely representable.
- Result: the current Arpeggiator merges simultaneous unison inputs and emits identical MIDI/source/timestamps when driven separately by distinct source IDs. A downstream resolver cannot recover part ownership from that output. This is an explicit ownership/merge semantic boundary, not just a missing field on the advance feed. Part-owned data implementation was not started before resolving it; B1 is not DONE.
- Probe: Tests/D63ProvenanceProbe.h, explicitly invoked through ProjectSessionTests --d63-provenance. It exercises the real native Arpeggiator node using the existing DSP harness. It is a diagnostic (exit 2 = NEEDS_REPLAN), not a default CTest asserting that ownership loss is desirable. It does not simulate actual clip playback or prove full rack routing/chase.
- Commands/results: `rtk proxy cmake --build build-tracktion-matched --target ProjectSessionTests --parallel 4` passed (five warnings in pre-existing test helpers). `rtk proxy build-tracktion-matched/ProjectSessionTests_artefacts/Debug/ProjectSessionTests --d63-provenance` exited 2, reporting source IDs 3593469953/3593469954, output source 2 in both runs, and one simultaneous unison attack. `rtk proxy ctest --test-dir build-tracktion-matched -R '^ProjectSession$' --output-on-failure` passed 1/1 in 32.75 seconds; after that run, only the diagnostic's synthetic input IDs changed and the diagnostic was rebuilt/repeated with the same result.
- Superseding user clarification: articulations must never overlap. The conflicting-part/unison behavior investigated by the probe is not required. Do not introduce distinct generator voices. Replan one effective target-node timeline, atomic rejection of conflicting articulation spans and original-attack chase through existing transforms. The diagnostic documents information loss, not a requirement to refactor the arpeggiator. Mockup approval remains valid.

## D63-B2 — Part lifecycle and persistence

- Status: TODO. Dependency: B1.
- Ownership: existing part editing/clipboard, save/load, rack row removal and corresponding ProjectSession test helpers.
- Complete direction copy/move/trim/slip/split/scale/loop mappings, initial-state preservation, row-identity migration and unavailable targets. Keep schema 3 and atomic saves.
- Checks: round-trip, independent duplicates, undo/redo, old documents, failed mutations/loads, target removal and restoration, transfer to a track without the target.
- Commands/results: not run (PLAN).

## D63-B3 — Node-local playback and chase

- Status: TODO. Dependencies: B1, B2.
- Ownership: RackPerformanceNodes.h, ClipAdvance.h/ClipAdvanceNode.h, generated graph integration if needed, existing Transport/rack-performance checks.
- Complete configured-default resolution, per-attack row choice, sustained-note reconstruction, output keyswitch ordering and note-off/advance ownership. Preserve live input and old clips. Implement bounded capacity failure and scoped cleanup.
- Checks: sustained Legato across a later Staccato change; multiple resumed rows; simultaneous direction/attack; all relevant trigger types; loops, seek, stop, mute/bypass, graph replacement, variable buffers/sample rates and capacity failure. Existing D59 MIDI transforms and advance behavior must pass regression checks.
- Commands/results: not run (PLAN).

## D63-B4 — Piano roll and commands

- Status: TODO. Dependencies: B1–B3 and reviewed local mockup.
- Ownership: PianoRoll.h/.cpp, Commands.h/.cpp, MainCommands.cpp, command-context integration and ComposerStyleKit only where the approved local mockup requires it.
- Implement the single Split's mini lanes, folding/scrolling, spans, focused selection, existing tools/clipboard and keyboard commands. Integrate approved design rules into UI/DESIGN.md without creating a second design authority.
- Checks: command registration/availability/bindings; gesture undo and cancel; active part switching; full labels; no/missing node; dense rows and minimum window. Real component snapshot compared with the mockup.
- Commands/results: not run (PLAN).

## D63-B5 — Verification and handoff

- Status: TODO. Dependencies: B1–B4.
- Ownership: relevant tests, D63 spec and handoff; TASKS.md only when acceptance permits.
- Run the spec's verified repository configure/build/CTest commands. Record actual automated results separately from GUI snapshot, user gestures, listening and hardware timing. Publish READY_FOR_REVIEW with modified paths and known limits; request the separate high-reasoning REVIEW session.
- Keep D63 in TODO while critical tests, review or required user acceptance remain missing. Do not begin D65.
- Commands/results: not run (PLAN).

## B1 resumed BUILD — 2026-11-06

- Authorization: user reconfirmed the existing approvals; no repeat approval is required for the recorded single-Split, conflict-rejection and original-attack chase contracts. The earlier provenance diagnostic is historical evidence, not a reason to reopen those product decisions.
- Implemented the single-Split guard in Source/ArticulationValidation.h, shared by direct node creation/duplication, rack-preset insertion/replacement, track-preset import and project-open validation. Counts include bypassed and disconnected nodes and every rack instance on a track. Conflicting imports are refused before constructing/replacing the current edit; existing data is never stripped.
- RackEditor disables the occupied track's creation item. Existing duplicate/preset Result handling reaches the current status label and retains selection on rejection. No new user action, dialog or logging surface.
- Tests added in Tests/RackPerformanceChecks.h and Tests/RackChecks.h for model rejection, bypass, replacement, cross-slot insertion, separate tracks, import/open rejection, unchanged returned selection and undo history, and real MainComponent status/selection feedback for duplication and preset insertion.
- `rtk proxy cmake --build build-tracktion-matched --target ProjectSessionTests ComposerDAWApp --parallel 4`: PASS (existing deprecation warnings). Initial focused ProjectSession CTest passed 1/1 in 35.08 seconds before the final separate-track/UI feedback assertions were added; final `rtk proxy ctest --test-dir build-tracktion-matched -R '^ProjectSession$' --output-on-failure` passed 1/1 in 35.81 seconds, including those assertions.
- B1 remains incomplete: stable direction data, effective-span conflict validation and playback/chase feasibility still need implementation and evidence. B2–B5 have not started. No app launch, native popup gesture, detached-rack/Browser gesture, new piano-roll component snapshot, listening, hardware or high-reasoning review is claimed.

## B1 typed MIDI context chunk — 2026-11-06

- Approved mixed-generator policy: the opted-in part's direction wins when a native generator merges its contribution with ordinary/live MIDI into one attack. The parent also authorized source-aware release accounting for context-bearing merged keys; all-no-context keys retain their existing release/merge behavior. No separate generator voices were introduced.
- Changed production paths: Source/RackMidiContext.h, Source/RackPerformanceNodes.h, Source/ClipAdvance.h, Source/ClipAdvanceNode.h, cmake/TracktionMidiSafety.cmake. Checks: Tests/D63ProvenanceProbe.h and the named D63Provenance entry in CMakeLists.txt. Existing single-Split guard/UI files were preserved.
- The build generates one consistent extended MidiMessageWithSource layout for graph, engine and consuming TUs, including direct engine-header includes. Dependency checkouts remain unchanged. Payload is value-only part/target/epoch and position data; MPE source identity retains its original meaning. Source-position units are explicit edit seconds or edit beats after owning-source conversion; generated attack beat is separate.
- Actual MidiNode and LoopingMidiNode retain the note-on's attack position before sustained reconstruction retimes MIDI to the located block. The looped path mirrors the existing cached-sequence, repetition and clip-offset mappings; generated MPE reconstruction retains the originating note timestamp too. Source part stamping does not opt clips into D63.
- Actual Arpeggiator processing retains bounded contribution context, chooses directed authority in either mixed input order, preserves it through generated attacks and pending/forced note-offs, and removes only the released contributor for context-bearing merged keys. Octave provenance checks the pitches and configured octave offsets that can actually generate the output; legacy velocity/channel/order are unchanged. Accounting uses 256 fixed slots. Ordinary saturation retains legacy output; adoption of directed authority without complete accounting flushes the generator's pending voices and latches contextOverflow. Reset, all-notes-off and overflow cleanup restore accounting. The B3 non-audio reporting owner is still required.
- Advance Timed/Event/Pending/Route payloads retain source context through read-ahead, sustained reconstruction, queue release and matching note-off. Advance eligibility and musical timing are unchanged; original clip MIDI is not replayed around upstream transformations.
- `rtk proxy cmake -S . -B build-tracktion-matched -DCMAKE_BUILD_TYPE=Debug -DJUCE_SOURCE_DIR=/Users/arcy/Documents/ChatGPT/DAW/.dependencies/tracktion_engine/modules/juce -DTRACKTION_ENGINE_SOURCE_DIR=/Users/arcy/Documents/ChatGPT/DAW/.dependencies/tracktion_engine`: PASS. Initial ABI builds exposed include-order and relative-include resolution errors; those were corrected before the successful builds and checks.
- `rtk proxy ctest --test-dir build-tracktion-matched -R '^(ProjectSession|D63Provenance)$' --output-on-failure`: PASS, 2/2 (35.66 seconds). After adding the final overflow-cleanup recovery and actual reconstructed-source-to-Arpeggiator assertions, `rtk proxy ctest --test-dir build-tracktion-matched -R '^D63Provenance$' --output-on-failure`: PASS, 1/1 (2.51 seconds).
- Final `rtk proxy cmake --build build-tracktion-matched --target ProjectSessionTests ComposerDAWApp TransportTests MidiEditingTests TracktionProbe --parallel 4`: PASS, exit 0. Existing deprecation warnings remain. Full CTest is reserved for parent review after this handoff; no old Transport binary is presented as current evidence.
- ABI dependency audit (`rtk proxy python3 -c ...`, reading linked objects from each target's link.txt): PASS, exit 0; 339 active object dependency files across ComposerSession, ProjectSessionTests, ComposerDAWApp, TransportTests, MidiEditingTests and TracktionProbe; 107 use the generated payload header, zero use the original payload header. A preliminary unrestricted scan included stale unlinked build artifacts; no build data was deleted. `rtk proxy git -C .dependencies/tracktion_engine status --short`: exit 0, clean.
- Parent REVIEW followed by `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure`: PASS, 6/6 in 70.26 seconds (MidiEditing 0.51, ProjectSession 33.80, D63Provenance 0.29, Transport 28.32, PlaybackStartup 5.56, TracktionFeasibility 1.76). This closes the context chunk's full automated regression check; B1 as a whole remains open.
- Probe coverage: real source-node graph processing at locate in MPE/non-MPE modes, seconds source attack at edit second 10.5, second-loop/clip-offset source attack at edit beat 24.25; actual reconstructed source through native Arpeggiator; synthetic directed contribution in both input orders and both release orders; octave-equivalent inputs; bounded accounting failure and recovery; actual Split/outlet routing facts; early scheduling with original attack context on its owned release. These are context feasibility checks, not end-to-end direction playback acceptance.
- Remaining B1 work: stable row references (existing hidden outlet IDs are the preferred candidate), part-owned directions, atomic effective-span conflict validation and graph-built target/epoch/opt-in snapshots. The createNodeForMidiClip builder boundary can stamp those scalar values through a per-clip graph wrapper before actual track transformations; no global musical registry is required by this context chunk.
- B3 ownership gate: liveRoutes/clipRoutes still have one route per channel/pitch. A later attack of the same pitch can overwrite a held note's earlier articulation even with a non-conflicting direction timeline. Generic source note-off positions are their own OFF positions, not paired attack identities. Native source note-off pairing and bounded multiple-route ownership need a focused regression and implementation before claiming note-off/held-note acceptance; the explicit advance route context alone does not solve that case.
- B2 part lifecycle/persistence, B3 snapshot resolution/route ownership/lifecycle/capacity reporting, B4 UI/commands and B5 full validation/review remain open. No app launch, GUI gestures, listening or physical-hardware evidence was produced. TASKS.md was not edited by this chunk.

## Final verification — 2026-11-06

- Build: `rtk proxy cmake --build build-tracktion-matched --target ProjectSessionTests ComposerDAWApp TransportTests MidiEditingTests TracktionProbe --parallel 4` — PASS. Test-only refinements subsequently rebuilt ProjectSessionTests — PASS.
- Regression: `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` — PASS 9/9, 77.17 seconds. All four named D63 gates and the existing editing/session/transport/startup/feasibility gates passed.
- Snapshot command: `rtk proxy build-tracktion-matched/ProjectSessionTests_artefacts/Debug/ProjectSessionTests --d63-lanes /Users/arcy/Documents/ChatGPT/DAW/Specs/Assets/D63` — PASS. Expanded, minimum-window, dense, folded and unavailable real-component images were saved and inspected. Synthetic gestures are automated evidence, not user GUI acceptance.
- Review: main agent reviewed the final production ownership/threading and mutation paths; see review.md. Callback cleanup now distinguishes a current-block jump from already deferred cleanup, keeping reconstructed attacks valid while preventing unbounded ownership during saturation. A real PluginNode test proves the opaque boundary keeps ordinary/live and already routed messages while refusing unresolved directed messages.
- Dependency safety: Tracktion and its JUCE submodule report empty Git status. Final linked-object audit: 346 objects, 108 generated payload consumers, zero original consumers. No dependency checkout or installed JUCE was modified.
- No further production work or next task was started. D63 remains in TASKS.md for user visual/gesture and instrument/external-MIDI listening acceptance. Hardware timing, physical device-change behavior and allocator instrumentation remain unverified. Harness debug-assertion chatter/deprecation warnings are not silently treated as clean-runtime evidence.
