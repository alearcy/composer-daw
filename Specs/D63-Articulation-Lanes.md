# D63 — Articulation lanes

Status: COMPLETE AND USER ACCEPTED (2026-11-07). Production build, all nine CTest checks and main-agent review passed; the user confirmed all remaining functional/manual acceptance checks. D63 is removed from TASKS.md. Hardware timing measurements and allocator profiling are not claimed. The subsequently approved spacing/note-snap follow-up is recorded at the end; its new manual acceptance remains open.

## Purpose and predecessors

Extend [D59.3b](D59-FX-Composer.md) with part-owned articulation directions in the piano roll. Reuse its Articulation Split, output keyswitches, advance and note-off ownership. Extend the existing part editing, command registry and lane rendering; do not replace them.

User decisions:

- Directions live on the timeline, not on individually assigned notes.
- Show every articulation of the track's single Articulation Split. Latest user decision: at most one Split across all racks of a track; the earlier multiple-node/grouping requirement is superseded.
- One compact mini lane per articulation, comparable to the existing Loop/Punch bands.
- A direction lasts until the next direction for that node or the part's visible end.
- Directions belong to the MIDI part and follow its move, copy and loop.
- Before the first direction, use the default already configured on the Split.
- A note resumed by chase uses the articulation at its original attack. Starting inside a legato must resume that legato.
- User clarification after the B1 diagnostic: articulations must never overlap. There is one articulation in force on the track's single Split timeline, including where MIDI parts overlap. Do not introduce distinct generator voices to support simultaneous conflicting part articulations. Reject edits that would create conflicting effective articulation spans; preserve the existing musical state on rejection.
- At most one Articulation Split may belong to a track, across all its rack slots. Bypassing, disconnecting or folding an existing Split does not free that slot. Central validation must cover creation, node/rack duplication, clipboard, preset/template insertion or replacement, and imported state. Replacement of the existing node is allowed only when the resulting state still has at most one. Refuse invalid operations atomically; never silently delete existing nodes or project data.
- User feedback policy: if the track already contains a Split, the rack context menu keeps the Articulation Split creation item disabled. A duplicate or preset-load operation that would introduce another Split is rejected atomically and reports an English error in the existing bottom-right message log: "This track already has an Articulation Split." Use the existing result/status pipeline, not a new dialog or logging surface. Rejection must not add partial rack content, alter selection or create an empty undo step. The domain guard still validates direct calls and other insertion paths independently of the disabled menu.

## Approved UI contract

Authority: [UI/DESIGN.md](../UI/DESIGN.md), ComposerStyleKit. On 2026-11-06 the user explicitly authorized a locally generated mockup in place of Claude Design, using the existing documented style.

Approved mockup: [interactive editor](../UI/Mockups/D63-Articulation-Lanes.html), [expanded snapshot](../UI/Mockups/D63-Articulation-Lanes.png), [folded group snapshot](../UI/Mockups/D63-Articulation-Lanes-folded.png). These are design previews, not running DAW components. The user approved revision 1 on 2026-11-06 ("approvo"). This mockup is the implementation reference and must be compared with a real JUCE component snapshot.

- An Articulations band sits below the piano-roll locator band and above the note canvas, sharing its horizontal zoom, scroll, grid and part bounds. Velocity and controller lanes remain below the notes.
- The band edits only the active part, including when several parts are open.
- One header names the rack and its sole Articulation Split; its chevron folds the mini lanes. It starts expanded. No node selector or multi-node group navigation.
- Each articulation has a 20-pixel row with its full name in the fixed caption column using the 11-pixel kit small font (approved spacing revision, 2026-11-07). Widen the shared caption column as needed, within the existing layout constraints; do not truncate names silently.
- A held horizontal span shows the articulation in force. The initial default span is subdued and not an editable direction; explicit changes have an editable start grip. Span ends are derived, never independent duration handles.
- Use track colour for spans, existing accent/focus/selection rules, and existing palette roles for surfaces. No new palette, decorative separators or nested node menus.
- A bounded vertically scrolling articulation area and its foldable header preserve usable note-grid space with many articulation rows. Verify its height at the 1024 × 640 minimum and long labels; do not silently squeeze the note grid to zero.
- No Split: an explicit empty state; editing commands disabled. Missing referenced nodes/rows: visible unavailable data, never silently rebound.
- Proposed gestures: Draw inserts at the nearest active-part note attack in the clicked row; Select selects and drags a start horizontally or to another row of the same node; Erase deletes an explicit direction. Alt bypasses snap; Escape cancels without history. A move replaces a direction already at the destination beat for the same node, in one undo step. No free duration resizing or cross-node retargeting by dragging.
- Shared copy, paste, duplicate and delete apply to articulation selection when focused. Keyboard commands provide insertion in the focused row at the edit cursor and movement between rows/directions. All new actions, including show/fold/focus actions, use the registry, Actions, Commands search, assignable keys and live shortcut tooltips. Preserve native text editing.
- Group folding, visibility and band scroll are view state, not musical undo steps. A completed musical gesture is exactly one Tracktion undo transaction.

## Data and editing contract

- Tracktion MIDI clip state owns a namespaced child containing directions. Each direction has a stable ID, source-content beat, rack/node identity and stable articulation-row identity. No parallel musical model and no generated keyswitch notes in the visible MIDI sequence.
- Give existing rows persistent identities without changing their configured values or creating spurious undo entries. Existing outlet identities should be reused if they cover removal/reordering correctly; otherwise add a row ID on the existing row owner. Names, triggers and numeric row positions are not identities.
- Validate finite positions, part bounds, target ownership and valid identities on mutation/load. At most one explicit direction per node at one source beat; inserting there replaces it atomically. Default articulation is not copied into every part as an artificial event.
- Resolve names and triggers from the node so renaming a row or changing its keyswitch does not invalidate directions. Removing a preceding row must not retarget later-row directions. Removed targets remain stored as unavailable; undo restores them. Never bind an unavailable ID to a newly created row with the same name/index.
- Move, trim, slip, time scaling, split, duplicate, clipboard, track transfer and loop must carry the directions using the same content-to-edit beat mapping as notes. Audit all part mutation paths rather than only duplicatePart.
- A right-hand split and a left trim preserve the articulation in force at the new visible start, even if its explicit change was before the cut. Each loop repetition reconstructs its own initial state, without inheriting the last repetition's final articulation.
- A move/copy to a track without the original target preserves unresolved data; it does not modify the destination rack or guess a match. No remapping UI in D63.
- Store in the existing schema 3 extension used for automation/performance. Do not create a per-task schema bump. Old projects without directions retain their existing D59 playback. Save through the existing atomic .composer writer; loading and failed saves must preserve the current document.
- Standard MIDI File interchange does not gain a new private format in D63; document that these rack-specific directions are preserved in .composer only.

## Playback contract

- Apply directions to the track's sole Split. Different tracks remain independent. The one-node-per-track invariant prevents multiple parallel/serial Splits on that track; upstream MIDI transformations must still be respected.
- A direction is routing intent, not a broadcast MIDI trigger. Do not synthesize a global keyswitch that accidentally selects another Split or reaches an unrelated instrument.
- Only parts with explicit directions for a particular Split opt into D63 authority for that Split. Before their first change use that node's configured Active base value, not playingRow from previous transport activity. Parts without such directions retain D59 behavior, including existing triggers, automation and macros.
- For an opted-in part, the direction determines clip-note routing at the note's musical attack; existing trigger/channel/macro selectors must not silently override it. Live input keeps its existing routing behavior. Output keyswitch generation remains owned by ArticulationSplitNode.
- Latest approved mixed-generator policy (2026-11-06): if a generator merges an opted-in part's contribution with ordinary-part or live input into one attack, the opted-in part's direction wins for that shared attack. Keep the generator's existing merge behavior; separately generated ordinary/live attacks retain D59 routing.
- Hold a note's chosen output, advance and cleanup ownership until its note-off. Later directions affect subsequent attacks and do not reroute or retrigger held notes.
- At start/locate, for every sustained note being resumed, resolve the direction at its original attack, emit that row's output keyswitch before the resumed note-on, and keep its eventual note-off on that row. Resolve new attacks independently at their own time. A change exactly on an attack applies before that note; note-offs remain ordered before repeated note-ons.
- Directions remain stored with their parts, but their effective spans must not assign different articulations to the same Split at the same timeline position. Validate conflicting spans on direction and part edits, including move, copy and loop; refuse the conflicting operation atomically rather than choosing an arbitrary winner or creating separate generator voices. Compile a uniquely resolved timeline per target node. The original-attack chase contract remains in force.
- Extend the existing graph/feed interfaces with attack context where needed. The one allowed Split may sit downstream of transformations and must still receive the actual upstream MIDI path; never duplicate original clip notes into it to bypass transforms. Keep the existing advance eligibility separate from direction support.
- Original attack context must survive the existing advance path and sustained-note reconstruction. For newly generated attacks (for example an arpeggiator), evaluate the direction at the generated attack's musical position in its source part; ambiguous or lost provenance is a NEEDS_REPLAN condition, not permission to guess.
- Approved external-plugin boundary (2026-11-06): the user selected "Segnalare il percorso non supportato e impedirne il playback con direzioni, conservando tutti i dati". An enabled external MIDI plugin upstream of the Split is unsupported because the plugin API loses typed part/attack provenance. Refuse transport playback with an English status error, preserve directions and routing, and block directed MIDI at that boundary if it changes during processing. External instruments after the Split, disconnected branches, native transforms and native bypass remain supported. Do not infer provenance from equal pitch, channel or timestamps.
- D63 adds no new advance capability: preserve the eligibility and timing of existing D59 advance paths, and make no early-playback claim for currently ineligible topology.
- Stop, seek, loop wrap, mute, bypass, graph replacement and device/sample-rate changes must not leave pending notes, duplicate attacks or stale direction state. Bypassed nodes preserve existing passthrough behavior.

## Architecture and threading

Existing integration points inspected during PLAN:

- Source/ProjectSession.h and .cpp: part identity, Tracktion undo, controller lanes, duplicatePart, splitParts and schema-3 save/load.
- Source/ProjectSessionRacks.cpp: node discovery and removeArticulationRow, which currently shifts numeric row settings and outputs.
- Source/RackPerformanceNodes.h: ArticulationSplitNode, Active, playingRow, trigger matching, per-note routes, keyswitch emission, advance queue and chase; advancedSplit currently selects only the first eligible node.
- Source/ClipAdvance.h and ClipAdvanceNode.h: immutable clip timeline, Channel, source filtering, sustained reconstruction and graph replacement. Current timeline/events do not retain part identity or original-attack articulation.
- Source/MidiChaseState.h and MidiStateChaseNode.h: existing controller-state chase. Do not conflate the controller chase preference with required articulation routing reconstruction.
- Source/PianoRoll.h/.cpp, Commands.h/.cpp and MainCommands.cpp: rendering, gesture selection and shared command dispatch.
- cmake/TracktionMidiSafety.cmake: generated Tracktion translation units. Keep installed JUCE and dependency checkouts untouched.

Build immutable, typed playback direction data outside the audio callback, bound to the correct track/rack instance/node. Resolve musical beats through Tracktion's tempo/clip mapping before publishing. Keep dynamic strings, ValueTree traversal, identity lookup, sorting and allocation off the audio thread. Use graph-owned immutable snapshots and existing ownership patterns; graph replacement must not destroy the last owner on the audio thread.

Playback payloads carry only the bounded context needed for target lookup and note ownership. Preallocate event/route storage before processing; define and test capacity checks before writes, report overflow outside the callback, and recover with scoped note cleanup rather than silent event loss. No blocking locks, disk/network I/O or GUI calls in callbacks.

The first BUILD step must prove per-part provenance through actual rack paths and generated notes before UI implementation. If existing MPESourceID/graph interfaces cannot carry it safely with a bounded extension, stop for architectural replanning. Do not introduce a second MIDI graph to make tests pass.

## Acceptance and proof

1. UI shows every row of the track's sole Split; its header folds without changing musical data. Creating or inserting a second Split through any path is refused atomically across all rack slots, even when the first is bypassed. The same action on another track is allowed. Dense and minimum-window states match the local mockup on a real component snapshot.
   Verify the creation menu item is disabled when occupied and re-enabled after the existing Split is removed. Verify failed node/rack duplication and preset insertion preserve state/history and display the rejection in the existing bottom-right message log, including Browser and detached-rack entry points where applicable.
2. Insert/move/change/delete and clipboard operations are available through registry commands and use one undo step; cancel restores the original state. Invalid positions/targets are refused without partial changes.
3. Default comes from configured Active. Different tracks with the same trigger remain independent. Parts without directions and live MIDI preserve D59 behavior.
4. A Legato note spans a later Staccato direction. Restart inside it resumes that note as Legato, while a later new attack is Staccato. Verify keyswitch-before-note order and matching note-off ownership, including advanced notes. Conflicting effective articulation spans for the same Split are refused without changing the project; separate generator voices for conflicting part articulations are not required.
5. Move, duplicate, copy/paste, split, trim, slip, scale and part/transport loops preserve audible direction intent. Independent copies do not share mutable data. Target deletion/row shifts and undo never retarget directions accidentally.
6. .composer save/reopen preserves direction IDs/positions/targets, old projects preserve playback, malformed data does not corrupt the current document, and existing atomic save behavior remains intact.
7. Test start/stop/seek, graph rebuild during playback, mute/bypass, variable buffer sizes, sample rates, capacity failure and teardown. Instrument/external MIDI listening and physical timing remain separate from event-stream/render assertions.

Existing commands to use during BUILD, not executed as proof during PLAN:

```sh
rtk proxy cmake -S . -B build-tracktion-matched -DCMAKE_BUILD_TYPE=Debug -DJUCE_SOURCE_DIR="$PWD/.dependencies/tracktion_engine/modules/juce" -DTRACKTION_ENGINE_SOURCE_DIR="$PWD/.dependencies/tracktion_engine"
rtk proxy cmake --build build-tracktion-matched --target ComposerDAWApp ProjectSessionTests TransportTests MidiEditingTests TracktionProbe --parallel 4
rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure
```

Use focused checks in the existing ProjectSession and Transport harnesses, including rack-performance/chase checks. GUI gestures and listening remain user acceptance; record their results separately. Mandatory high-reasoning REVIEW follows BUILD. Remove D63 from TASKS.md only after all required evidence is available.

## PLAN evidence and outstanding gates

- 2026-11-06: interview decisions recorded above; repository status inspected (source tree is untracked, so no clean-baseline diff can be assumed).
- rtk proxy graphify update .: passed; 9911 nodes / 23106 edges. Graph query located piano-roll and rack boundaries; source reads established the limitations above. Graph is navigation evidence only.
- No production code, dependency, UI contract or project file modified. No build, CTest, app launch, gestures, listening or hardware validation performed.
- Mockup revision 1, 2026-11-06: local interactive preview uses current tokens.json 1.9.0, 10-pixel locator-style mini lanes, two expanded Split groups, fixed full-name captions, selected Staccato direction, default spans, held Legato note and velocity. Group folding, direction selection and band visibility are simulated locally. Tool glyph paths and equal-white-key geometry follow ComposerStyle.cpp; octave labels use the project's C3 = MIDI 60 convention.
- `rtk proxy node /private/tmp/d63-verify.cjs`: passed using installed Playwright and headless Chrome, after the initial sandbox launch was denied and an escalated launch was authorized. Checks: two groups/seven 10px lanes, group folding, selected-direction status, whole-band visibility, no clipped desktop captions, no horizontal page overflow at 320px, no JavaScript errors. Expanded/folded PNGs rendered at 1024 logical pixels and 2x scale. This validates the mockup only, not JUCE, MIDI or the audio engine.
- Preview inspected visually; corrected keyboard alignment to the kit geometry. Intentional 9px locator-style labels and 11px secondary text follow UI/DESIGN.md. The generic tiny-text hook finding is retained as a documented project-specific exception; no Impeccable command, suppression configuration or .impeccable folder was introduced.
- 2026-11-06: user approval ("approvo") recorded for PLAN 1 and local mockup revision 1. Ready for a separate medium-reasoning BUILD session, starting at D63-B1. Dense overflow, missing targets and real minimum-window integration still require BUILD evidence; approval is not implementation or runtime acceptance.

## B1 BUILD evidence — 2026-11-06

The approved provenance gate found an architectural ambiguity and BUILD stopped as NEEDS_REPLAN. No clip storage, production playback or UI implementation was started. The approved functional/UI requirements are not relaxed.

- Source/RackPerformanceNodes.h:679, 821–841: held notes retain no part/source identity and equal channel/pitch inputs merge. Lines 929 and 976: generated note-ons use the node's source, not the originating source. Source/RackMidiNodes.h:175–191 also keys note routing by channel/pitch, so distinct-origin cleanup needs an explicit contract across the shared MIDI layer, not a Split-only patch.
- Tests/D63ProvenanceProbe.h exercises the actual native Arpeggiator using distinct synthetic source IDs and the existing PluginRenderContext harness. Input A alone and B alone produce identical MIDI bytes, timestamp and output source. Two simultaneous unison inputs produce one attack. This demonstrates information loss at the generator; it is not a full clip/rack playback acceptance test.
- `rtk proxy cmake --build build-tracktion-matched --target ProjectSessionTests --parallel 4`: PASS. Five warnings in pre-existing test helpers (deprecated writer API and enum/float comparisons).
- `rtk proxy build-tracktion-matched/ProjectSessionTests_artefacts/Debug/ProjectSessionTests --d63-provenance`: exit 2, deliberately signalling NEEDS_REPLAN. Input sources 3593469953/3593469954; output source 2 for each; one unison attack. A CoreMIDI initialization warning was printed; the probe itself uses in-memory MIDI.
- `rtk proxy ctest --test-dir build-tracktion-matched -R '^ProjectSession$' --output-on-failure`: PASS, 1/1, 32.75 seconds. The final rebuild only changed the probe's synthetic source IDs to avoid collisions with engine-generated IDs; the probe was repeated afterwards. The normal CTest does not invoke the diagnostic branch.
- No Source/ or dependency files changed; no new command/action exposed in the application. New diagnostic header and explicit test-binary option only, plus task records. No full-suite/app/GUI/listening/hardware or real-time proof claimed.

Required PLAN decision: define ownership when a native generator combines notes from multiple parts, especially equal channel/pitch notes carrying different downstream directions. Preserving distinct originating voices fits independent part-owned articulations, but changes generator merge and note-off ownership semantics. Preserving the current merged output needs an explicit conflict policy and cannot reconstruct ownership from its existing output. Define that contract and the part/original/generated attack payload before resuming B1; do not guess which part wins or implement a second MIDI graph.

### Superseding user clarification

The user subsequently stated that articulations cannot and must never overlap. This supersedes the simultaneous-conflicting-part requirement and the distinct-generator-voice proposal above; those paragraphs document the investigation history, not the new implementation contract. The generator diagnostic remains factual, but that unison example no longer establishes a required D63 behavior. Revise B1 around one effective articulation timeline per Split, with atomic conflict rejection and the original-attack chase requirement preserved. Do not alter arpeggiator merge semantics to solve the withdrawn case. The revised playback/validation design still needs to establish chase through existing transformations; no implementation success is inferred from the clarification.

The next user clarification limits each track to one Articulation Split across all its racks. This supersedes every earlier multi-Split acceptance/proposal in the investigation history. Mockup revision 2 removes the second group; remaining lane geometry and interactions are unchanged. Centralize the uniqueness invariant at the rack mutation boundary and test every insertion/duplication/import path, not only the Add Node menu. Existing projects must never be silently stripped of extra nodes; define and verify non-destructive validation before changing load behavior. The approved original-attack chase requirement remains unchanged.

Mockup revision 2 verification: `rtk proxy node /private/tmp/d63-verify.cjs` passed for one Split, four 10px lanes, folding, direction selection, band visibility, full desktop captions, 320px page overflow and no JavaScript errors. Expanded/folded PNGs regenerated. Existing compact typography is unchanged. No DAW production code/build/tests changed in this clarification step.

Further feedback clarification: prevent direct creation in the rack context menu; show duplicate/preset rejection in the existing bottom-right string log. Existing integration: RackEditor::onResult is already connected to MainComponent::showResult. Reuse that path and test the visible message; an internal failed Result alone does not satisfy acceptance. This clarification changes the spec/build record only; no new production checks were run.

## Resumed B1 implementation — 2026-11-06

The user reconfirmed that the latest requirements were already approved. BUILD resumed without another approval request. The single-Split guard now covers direct creation/duplication, rack preset insertion/replacement, track-preset import and project opening. Occupied-track creation is disabled in the existing menu; duplication/preset rejection reuses the existing status log. ProjectSessionTests and ComposerDAWApp built successfully; focused ProjectSession CTest passed 1/1 in 35.81 seconds, including state/history/selection preservation and MainComponent status feedback. See the build record for paths and commands. This is partial B1 evidence only: direction storage, conflicting-span validation, playback/chase, piano-roll implementation, lifecycle/persistence checks, manual acceptance and high-reasoning review remain outstanding.

## Final automated evidence — 2026-11-06

- The user requested main-agent-only work; no further delegation was used. The approved mixed-generator direction precedence and external-MIDI boundary are implemented.
- `rtk proxy cmake --build build-tracktion-matched --target ProjectSessionTests ComposerDAWApp TransportTests MidiEditingTests TracktionProbe --parallel 4`: PASS. Subsequent test-only refinements rebuilt ProjectSessionTests successfully. Verified local dependency checkouts are unchanged.
- `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure`: PASS 9/9 in 77.17 seconds. Gates: MidiEditing, ProjectSession, D63Provenance, D63Directions, D63Playback, D63Lanes, Transport, PlaybackStartup and TracktionFeasibility.
- D63Playback includes actual native rack renders and an offline locate inside held Legato after a Staccato change, generated attacks upstream of the Split, outlet and note-off ownership, graph/advance rebuild, stop, rates/buffers, bounded deferred cleanup, and real ExternalPlugin/PluginNode boundary checks. D63Lanes covers registry/edit dispatch, staged gestures, Alt, Escape, one-step history, active-part-only editing, clipboard, dense/long/missing states and saved view scroll.
- `rtk proxy build-tracktion-matched/ProjectSessionTests_artefacts/Debug/ProjectSessionTests --d63-lanes /Users/arcy/Documents/ChatGPT/DAW/Specs/Assets/D63`: PASS; real JUCE component snapshots saved as expanded, minimum-window, dense, folded and unavailable images. They were inspected against the approved local mockup; the retained six-tool toolbar and Actions/Commands placement of show/focus are explicit in UI/DESIGN.md and await user visual agreement.
- Main-agent high-reasoning ownership/threading review is recorded in [review.md](D63-Articulation-Lanes/review.md). The linked-object ABI audit found 346 objects, 108 generated payload consumers and zero original payload consumers. This is build evidence, not physical timing or allocator instrumentation.
- No GUI app launch, user gestures, listening, external MIDI hardware timing or allocator-instrumented real-time validation is claimed. Broader harness JUCE debug-assertion chatter and deprecation warnings remain visible; passing CTest does not mean an assertion-free harness. Required user runtime acceptance remains open; the task was not removed from TASKS.md.

## User runtime feedback — 2026-11-06

The user reports that the implementation appears to work and confirms testing the single Articulation Split per track, part-owned articulation retention, and a change falling inside a held note. These are user-reported runtime checks, distinct from the automated evidence above. No additional save/reopen, hardware timing or full acceptance claim is inferred. The user also requested compound Sends (notes, CC, channel, keyswitch velocity and bank/program selection); that extension is in the requirements interview and is not implemented or approved by this feedback.

## Compound Sends addendum — 2026-11-06

Status: IMPLEMENTED AND USER ACCEPTED (2026-11-07). The user approved this addendum with "Approvo" on 2026-11-06. This extends the existing D59.3b Sends field and D63 playback, not the Trigger grammar. The final interview excludes velocity entirely and retains notes, CC, an optional Sends channel and bank/program selection. Implementation and review stayed on the main agent.

### Input and meaning

Reuse the current Sends text editor. Separate entries with commas; accept surrounding whitespace and case-insensitive prefixes and note names. Keep the application's existing pitch-name convention (C3 is middle C).

| Entry | Meaning |
| --- | --- |
| `F0` | Send the note keyswitch using the existing velocity 100 and matching note-off behavior. |
| `CC1:23` | Send controller 1 with value 23; controller and value are 0–127. |
| `CH1` | Use MIDI channel 1 for every message generated by this Sends field, wherever CH appears in the list. Channels are 1–16. This never remaps musical notes. |
| `PR0:0:1` | Send Bank MSB 0 (CC0), Bank LSB 0 (CC32), then program 1. Banks are 0–127; displayed programs are 1–128, matching the existing PC convention. Program 1 emits MIDI program value 0. |

Examples: `F0,CC1:23`, `F0,CH1,CC11:10`, `F0,PR0:0:1`. Multiple notes and multiple CC/PR entries are allowed. At most 16 message entries and one CH modifier are accepted per row, bounding storage and emitted events. Without CH, use the triggering musical note's channel, as today. Empty Sends explicitly sends nothing; an unconfigured field continues to follow its Trigger.

Do not add V syntax, velocity thresholds, musical-note transforms, compound Triggers, or a new editor/action. A typed unsupported V entry is an error, not silently ignored.

### Playback and ownership

- On the existing activation/chase emission points, send message entries in written order before the musical note-on at the existing advanced timestamp. CH is a field-wide modifier, not an emitted message. Each PR expands in MSB, LSB, Program order. Keep each note keyswitch's existing note-on/note-off pair ordered together.
- Preserve row/outlet targeting: a Sends message reaches only that articulation's wired output. Preserve directed attack context, original-attack chase, matching musical note-offs, native generator precedence, bypass and the unsupported external-plugin boundary.
- Initialize the selected row on every destination channel that needs it; activity on another channel must not suppress required setup. Reset this bookkeeping on the existing start/locate/reset boundaries and on an effective Sends configuration change.
- Sends CC and program messages affect the destination instrument's channel state, including held notes on that channel; no per-note isolation or automatic controller restoration is promised. Do not silently reorder the user's sequence to infer library-specific behavior.
- Parse and compile on the message thread. Publish a coherent fixed-size configuration; never parse text, allocate or lock in the audio callback. Account for the full expanded sequence before writing, preserving existing bounded overflow reporting and note-release protection.

### Validation, persistence and UI

Reject the complete edit on malformed entries, empty entries within a nonempty list, out-of-range numbers, excess entries or repeated CH modifiers. Preserve the previous configuration and undo history on rejection; use the existing visible error path. Successful editing is one Tracktion undo step.

Keep legacy stored single-message Sends and accepted single-message text (`CC32 3`, `PC 5`, note names, empty) compatible. Add compound persistence within the existing node ValueTree; preserve row identity, presets, duplication, save/reopen and undo/redo without a project schema bump. Never truncate a compound field to an older packed single message. Invalid imported compound data must be reported without deleting it or silently playing a partial sequence.

Keep the current Trigger / Sends / Articulation / Advance layout. Update the Sends tooltip and accessible description with the new grammar and program numbering; let the node grow to display the complete value according to UI/DESIGN.md. No new toolbar control or command is needed for this existing edit action. Compare a real component snapshot containing a long compound example before visual sign-off.

### Required proof

Focused parser and persistence checks cover examples, case/whitespace, boundaries, rejected V and duplicate CH, malformed/overflowing numbers, legacy state/text, atomic rejection, history and save/reopen. Actual Split/outlet render checks verify message bytes, text order, PR expansion, explicit/default channels, channel-specific setup, no musical velocity/channel changes, chase/advance, held-note release, bypass and capacity failure without a partial setup. Run the affected existing D63 regression gates and production build; record main-agent high-reasoning review of configuration publication and event bounds. User library/listening acceptance remains separate from automated results.

### Implementation evidence

- `Source/ArticulationSends.h` owns strict bounded parsing and canonical text. The Split reads legacy packed integers, including XML numeric strings, and stores new sequences in the same row property. Installed Tracktion LockFreeObject publishes coherent fixed-size configurations; parsing, allocation and retirement remain outside the callback. Setup state is per destination channel. Complete expansion is checked in emission order and again after release cleanup; invalid imported configuration is retained and playback is refused/reported.
- The existing Sends field and node grow to show the complete value, with updated tooltip and accessible description. [Real JUCE snapshot](Assets/D63/D63-compound-sends.png) inspected; existing kit colours, captions and controls retained. User library/listening acceptance remains pending.
- Build: `rtk proxy cmake --build build-tracktion-matched --target ProjectSessionTests ComposerDAWApp TransportTests MidiEditingTests TracktionProbe --parallel 4` — PASS. Final accessible-description refinement rebuilt ProjectSessionTests and ComposerDAWApp — PASS.
- Regression: `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` — PASS 9/9 in 75.85 seconds. D63Playback includes parser/model/outlet bytes and order, legacy states, history, document/preset round trips, row removal, maximum expansion, saturation, invalid imports and 2,000 audio blocks concurrent with 200 writes. Original-attack and advanced timestamp checks now exercise compound Sends.
- Final UI check after the accessible-description refinement: `rtk proxy build-tracktion-matched/ProjectSessionTests_artefacts/Debug/ProjectSessionTests --d63-lanes /Users/arcy/Documents/ChatGPT/DAW/Specs/Assets/D63` — PASS. Covers complete editor text, visible rejection, accessible grammar and maximum-width layout; regenerated snapshots inspected.
- Main-agent high-reasoning review is recorded in review.md. Tracktion and its JUCE submodule have empty Git status. Existing harness assertions, CoreMIDI diagnostics and deprecation warnings remain visible. No app launch, intended-library listening, hardware timing, VoiceOver or allocator instrumentation is claimed.

### Reported silent Staccato investigation — 2026-11-06

The user reported that `F0,CC1:10` did not work and returning to `F0` left the articulation silent, including after Stop/Play, without a visible error. The user confirmed the affected file is `Examples/Articulations.composer`. Read-only inspection found that its part 1076 direction at beat 12 still references deleted outlet 1074 and its old owner token. The current Split 1072 has a newly created Staccato outlet 1077 with a different token, already connected to Kontakt 1075. D63 intentionally retains the unavailable direction and suppresses its attacks rather than guessing a replacement; changing Sends cannot repair that reference.

Created `Examples/Articulations-repaired.composer`, explicitly retargeting that one direction to current Staccato 1077 and its verified owner token. Only those two attribute values changed. Byte comparison verified the remaining document, including all Kontakt state, music and routing, was preserved. The original file was not modified; its SHA-256 at copy time was `bcafbe90e4576ac2955cbab36367053b8dd6850a3c44f30de2547085998a100d`. Both repaired directions were checked against their actual row/node ownership. This is an explicit project repair, not automatic rebinding in the product.

The new `checkHostedSendsEdits` regression uses the native Label/TextEditor commit path, part directions and a real Tracktion ExternalPlugin wrapper around a capturing test processor. Both Split outputs merge into that same hosted receiver. It verifies repeated changes with coincident releases/attacks for `F0`, then `F0,CC1:10`, then restored `F0`; deletes/recreates Staccato and reproduces the missing attacks; explicitly repairs the directions and verifies the musical attacks and repeated keyswitches return for compound and single-note Sends. No production behavior was changed because the tested Sends transition reaches the instrument correctly for valid directions.

- `rtk proxy cmake --build build-tracktion-matched --target ProjectSessionTests --parallel 4`: PASS.
- `rtk proxy ctest --test-dir build-tracktion-matched -R '^(D63Directions|D63Playback|D63Lanes)$' --output-on-failure`: PASS 3/3 in 10.57 seconds. Existing harness assertion/deprecation chatter remains visible.
- The capturing receiver proves host-bound MIDI, not CSS/Kontakt sound or physical timing. The repaired copy still needs user library/listening confirmation; no GUI control, forced reload of the open project or Kontakt state rewrite was performed.

### CSS listening follow-up — 2026-11-06

The user confirms that repairing the direction recovered the articulation. With `F0,CC1:10`, CSS displays the low mod-wheel value but plays Sfz; restarting into Legato retains CC1=10 and therefore low dynamics. This is instrument listening evidence, distinct from the test processor's MIDI capture.

Source inspection confirms the Split emits note keyswitches at velocity 100. The [CSS user manual, pages 7–8](https://www.scribd.com/document/421490344/CSS-Manual-pdf) assigns the Staccato keyswitch's velocity range 97–127 to Sfz and provides a dedicated default keyswitch controller, CC58: values 11–15 select Spiccato, 16–20 Staccatissimo, 21–25 Staccato and 26–30 Sfz. Sending velocity-100 F0 plus CC1 is therefore not a reliable isolated Spiccato selector in the reported setup; the exact Kontakt callback precedence was not measured. The recommended next listening check is Sends `CC58:13` alone with CSS's default controller assignment, preserving CC1 for musical dynamics. Previously lowered CC1 still needs an explicit intended initial value or its existing controller lane. No arbitrary CC1 reset value, automatic controller restoration or velocity feature was added. CSS acceptance of the CC58 configuration remains pending; the earlier MIDI-only tests do not prove it.

### Immediate live selection correction — 2026-11-06

The user leaves velocity syntax excluded and requests that pressing a physical keyswitch updates the destination instrument immediately, without a musical note or running transport. This authorizes correcting existing live trigger delivery, not adding an editing action or changing clip direction timing. A matching live note, CC or program trigger sends its row's complete configured Sends at the trigger timestamp, on the configured Sends channel or the input channel. Repeated explicit live selection reasserts the setup. The input trigger and its note release remain consumed; an explicit empty Sends emits nothing. The following musical attack does not redundantly repeat an already applied setup. Existing outlet ownership, held-note releases, bounded event admission, bypass and error reporting remain in force. Part-owned/known clip-source events retain existing attack/chase/Advance timing. The same immutable configuration and emission path must serve immediate selection and normal note-attack setup, without allocation or GUI work in the callback. User keyboard/CSS confirmation remains separate from synthetic input and hosted-receiver tests.

Implementation: `selectLiveTrigger` in Source/RackPerformanceNodes.h queues an internal setup-only item in the existing preallocated output stream. Normal setup expansion, timestamp sorting, channel/outlet tagging and capacity preflight consume it; the marker is never emitted as MIDI. Capacity accounting excludes the marker itself and includes its full expanded Sends even when the same row is explicitly selected again. Clip provenance/source checks keep recorded selectors on their existing attack path. No state schema, command, velocity syntax or dependency checkout change was required.

Reproduction: the new checkImmediateLiveSends test failed before the correction with `D63 live Sends: keyswitch alone sends immediately at stopped transport, correct channel/time/outlet`. After correction, focused D63Playback passed 1/1 in 8.74 seconds. It checks stopped transport, nonzero input timestamp despite 250 ms row Advance, explicit/inherited channels, default note and compound CC/PR Sends, repeated selection, no duplicate setup on the next musical note, consumed physical release, held-note ownership, clip provenance/fallback, bypass, explicit empty Sends and complete rejection of a saturated setup batch. A real PluginNode chain (physical-event test source → Split → outlet → hosted ExternalPlugin receiver) confirms CC58:13 reaches the processor with transport stopped and no note-on reaching it. This proves host-bound delivery, not physical keyboard access or CSS visual response.

Final verification: `rtk proxy cmake --build build-tracktion-matched --target ProjectSessionTests ComposerDAWApp --parallel 4` passed; final test refinements and the other harnesses were built with `rtk proxy cmake --build build-tracktion-matched --target ProjectSessionTests TransportTests MidiEditingTests TracktionProbe --parallel 4`, also passed. `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 9/9 in 75.72 seconds. Tracktion and its JUCE submodule have empty Git status. Main-agent callback/ownership review is recorded in review.md. No physical keyboard/CSS visual test, app reload or listening is claimed; the running app must be restarted by the user after saving their current work.


### Approved extension: skip negative delay on phrase starts — 2026-11-07

Status: IMPLEMENTED AND USER ACCEPTED (2026-11-07). The user approved the per-row checkbox proposal and authorized implementation ("ok approvo, procedi"). The user confirmed that orchestral-library legato requires overlapping notes; exact-boundary adjacency is not legato.

Request: some legato libraries play the first attack on time and introduce latency only on transitions. Each Articulation Split row needs a checkbox choosing whether Advance applies to all musical notes or excludes phrase starts.

Approved UI and behavior:

- Add a per-row checkbox labelled `Skip first note` beside Advance, using the existing ComposerStyleKit control and row layout. Keep the full label visible; grow the node if required. Tooltip: `Keep phrase starts on time; apply Advance to legato transitions.` This written UI proposal was approved before implementation; compare a real-component snapshot afterward.
- Unchecked: retain current Advance behavior for all notes. Checked: the first attack of each legato phrase uses zero Advance; subsequent connected attacks use the configured row Advance. A new phrase starts after a gap, not merely at the beginning of a part or after transport starts.
- Confirmed overlap requirement: use original musical note times, before Advance. A new attack is connected only when a preceding musical note started strictly earlier and ends strictly after the new attack. Notes meeting exactly at a note-off/note-on boundary are not legato and remain on time. Evaluate overlap on the same MIDI channel and articulation row. A musical attack on another row restarts that channel phrase; returning to a previous row starts a new phrase. Simultaneous attacks starting a phrase all remain on time; do not turn chord ordering into false transitions. Keyswitch/Sends notes do not establish a musical phrase.
- Phrase classification must describe the original musical timeline rather than queued or sounding output state. Locate/chase and loop reconstruction must retain the original classification, without making every resumed note a first attack. Attacks on a different articulation row restart the phrase even if notes on the previous row are still held.
- Capture the effective Advance with each note ownership record and use that same value for its release. Later row-setting changes must not alter a held note release or leave hanging notes. Preserve Sends-before-attack ordering and existing advance eligibility; do not add live-input prediction or a new advance-capable topology.
- Store the option on the existing row owner, defaulting to unchecked when absent. Preserve it through row removal/index shifts, undo/redo, document save/reopen, node/track/rack copies and presets, without a schema bump. Expose the editing action through the shared command registry, Actions, Commands search and an assignable shortcut with explicit row context.

Focused acceptance:

- With Advance 100 ms and the option checked, each isolated attack is on time; the first attack in a connected phrase is on time and subsequent connected attacks are 100 ms early. With the option unchecked, all attacks retain current Advance behavior.
- Cover overlapping notes with Advance, exact-boundary transitions and gaps without Advance, simultaneous phrase-start chords, channel/row isolation and articulation changes according to the confirmed rule. Check note-off ownership when settings change during held notes.
- Check original-attack chase, loop wrap, stop/seek cleanup and existing capacity/error behavior. Classification and scheduling must remain bounded and allocation-free in the audio callback; perform a high-reasoning timing/ownership review.
- Verify model/history/persistence and row lifecycle, focused playback checks, production build and real-component snapshot. Keep synthetic timing, GUI use and intended-library listening as separate evidence.

Implementation is authorized. Verification results are recorded below when complete; D63 remains open in TASKS.md for required user acceptance.

Very short intervals: cap a connected note advance at the elapsed time since the phrase start, so a transition cannot precede its unadvanced initial attack. Its release keeps that same effective advance. Live input and currently ineligible advance topologies retain their existing immediate timing.


Implementation paths for the skip-first extension:

- Source/ArticulationPhrases.h owns fixed musical overlap state. Source/ClipAdvance.h and ClipAdvanceNode.h preserve original onset/end times through ordinary read-ahead, sustained reconstruction and rebuild catch-up.
- Source/RackPerformanceNodes.h selects and retains each effective Advance. Source/RackMidiContext.h extends existing bounded route records with retained Advance and exact attack lookup. Source/ProjectSessionRacks.cpp moves the row option during removal.
- Source/RackEditor.h/.cpp, Commands.h, MainCommands.cpp and MainComponent.cpp provide the kit checkbox and sixteen row-context registry actions. UI/DESIGN.md records the approved extension. Tests/ArticulationAdvanceChecks.h covers overlap timing, history, save/preset round trips, rebuild/selector edits, chase, short-interval caps and a real clip-feed/hosted-plugin offline render. Tests/RackChecks.h and CommandChecks.h cover the control, registry and updated action count; ProjectSessionTests.cpp invokes the focused checks.
- Real-component snapshot: [Skip first note](Assets/D63/D63-skip-first-note.png). It shows checked/unchecked rows, complete labels and the preserved fields/captions; it is automated component evidence, not user GUI or library acceptance.


Skip-first verification — 2026-11-07:

- `rtk proxy cmake --build build-tracktion-matched --target ComposerDAWApp ProjectSessionTests TransportTests MidiEditingTests TracktionProbe --parallel 4`: PASS. After the live-shortcut hint refresh refinement, `rtk proxy cmake --build build-tracktion-matched --target ProjectSessionTests ComposerDAWApp --parallel 4`: PASS.
- `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure`: PASS 9/9 in 76.38 seconds after the timing/retained-row correction. The earlier regression run exposed the old fixed action count; it was updated from 301 to 317 for the sixteen added row actions.
- Focused final timing gate: `rtk proxy ctest --test-dir build-tracktion-matched -R '^D63Playback$' --output-on-failure`: PASS 1/1 in 8.78 seconds. Includes strict overlap, gap/adjacency/chord starts, short-interval cap, sample rates 48 kHz/44.1 kHz, original-attack chase, rebuild/selector changes, release ownership, row removal/undo, document/preset round trips and an actual clip-feed/Split/hosted-plugin offline render.
- `rtk proxy build-tracktion-matched/ProjectSessionTests_artefacts/Debug/ProjectSessionTests --d63-lanes /Users/arcy/Documents/ChatGPT/DAW/Specs/Assets/D63`: PASS. Inspected the real node snapshot with full checked/unchecked labels beside Advance. Registry/undo/availability and live shortcut hint checks are included in D63Lanes. The final hint refinement is covered by the subsequent focused UI/session run recorded below.
- Tracktion and its JUCE submodule have empty Git status. Existing JUCE harness assertions, CoreMIDI diagnostics and deprecation warnings remain visible; no warning-free runtime claim is made. Main-agent timing/thread/ownership review is recorded in review.md.
- No running-app reload, physical keyboard/GUI acceptance, intended-library listening, hardware timing or allocator instrumentation was performed. Save current work and restart the app before user acceptance. Keep D63 in TASKS.md.

Final live-shortcut refinement verification: `rtk proxy ctest --test-dir build-tracktion-matched -R '^(ProjectSession|D63Lanes)$' --output-on-failure`: PASS 2/2 in 30.71 seconds. The checkbox tooltip updates when its row action is remapped, via the existing command-hint refresh. No further production change followed this check.


### Skip-first user acceptance — 2026-11-07

The user confirms: "confermo che ho provato e funziona" after testing the implemented per-row `Skip first note` option. Record this as user-reported functional runtime acceptance of the extension, separately from the build, synthetic timing and render evidence. No specific library, device, physical timing measurement or exhaustive acceptance procedure was stated. This confirmation closes the skip-first extension acceptance; the other outstanding D63 acceptance items remain open.


## Final user acceptance and closure — 2026-11-07

After the remaining manual checks were explicitly listed, the user confirmed: "ho verificato e funziona tutto". This records user-reported acceptance of lane editing and UI, playback/chase with articulation changes and the native arpeggiator, stop/seek/loop/bypass, persistence and row-removal undo, unsupported upstream external MIDI plugin rejection with retained data, and Sends/immediate physical selection at stopped transport. The earlier per-row `Skip first note` acceptance remains recorded separately.

D63, including compound Sends, immediate live selection and skip-first Advance, is complete. Remove its TODO entry from TASKS.md and retain this specification and its evidence. Earlier pending-acceptance statements are historical and superseded by this closure. No next task is started.

This is user-reported functional/manual evidence, not a new automated run. The existing production build, CTest 9/9 and final focused UI/session 2/2 results remain the automated evidence. No specific instrument/device configuration, measured physical timing, device-change stress test or allocator-instrumented real-time profiling is inferred from the confirmation. This documentation-only closure changes no source or project data and requires no test rerun.

## Approved follow-up: spacing and note-attack snap — 2026-11-07

The user approved the written proposal in this chat ("si approvo"). This supersedes the original 10-pixel locator-style rows in the linked mockup; all other D63 layout and playback contracts remain in force.

- Keep the 24-pixel foldable header. Use 20-pixel rows and the kit's 11-pixel small font, with 4 pixels below the header and 8 pixels before the keybed/note canvas. Padding is not an edit target. Preserve bounded scrolling and usable note space at minimum window size.
- Drawing and dragging a direction snap to the nearest actual note attack of the active part, retaining its exact unquantised beat. Chords share their attack. Ignore note ends and notes from other parts. Map trimmed, offset, moved and looped part source beats to project beats before choosing the nearest visible attack, then map back when committing.
- Alt bypasses note snap. If the active part has no visible attacks, placement stays free; do not fall back to the grid. Existing keyboard/grid-step commands keep their current semantics.
- Spans still end at the next direction; already-held notes retain their attack articulation. Preserve the existing conflict validation, atomic destination replacement, one-step undo and Escape cancellation.
- Scope: `Source/PianoRollArticulations.h`, its existing `Tests/ArticulationLaneChecks.h` harness, this spec, `UI/DESIGN.md` and real-component snapshots. No engine, schema, dependencies, registry actions or global snap setting changes.

Implementation and verification:

- `rtk proxy cmake --build build-tracktion-matched --target ComposerDAWApp ProjectSessionTests --parallel 4` — PASS (Debug app and test harness). Existing deprecation warnings in unrelated test headers remain.
- `rtk proxy build-tracktion-matched/ProjectSessionTests_artefacts/Debug/ProjectSessionTests --d63-lanes /Users/arcy/Documents/ChatGPT/DAW/Specs/Assets/D63/Spacing-Note-Snap` — PASS after the final drawing-gesture adjustment. Regressions cover free placement with no notes, exact humanised attacks/chords, drawing across gaps without carrying initial snap displacement, Select drag replacement/undo, Alt, source mapping for moved and looped parts, non-editable padding, dense scroll, fold and persistence. The existing suite also covers Escape and active-part editing.
- Main-agent review: note snap uses `session.notes(part)`, not all editor parts; the existing articulation source origin and loop window map candidates into project beats before selecting one. Only message-thread editor code changes; audio callbacks, playback ownership, schema and dependencies are untouched. The vertical budget includes the header and both margins, retaining at least 80 pixels for notes in the existing minimum-window/dense fixtures.
- Real-component [expanded](Assets/D63/Spacing-Note-Snap/D63-expanded.png), [minimum-window](Assets/D63/Spacing-Note-Snap/D63-minimum-window.png), [dense](Assets/D63/Spacing-Note-Snap/D63-dense.png), folded and unavailable renders are under `Assets/D63/Spacing-Note-Snap/`. Expanded/minimum/dense snapshots were compared with the approved written revision: 20-pixel rows, 11-pixel labels, 4-pixel upper gap and 8-pixel lower gap. These are JUCE renders, not live GUI acceptance.
- The focused runner exits successfully but logs non-fatal JUCE String/native-menu assertions and a CoreMIDI diagnostic in this environment; these diagnostics are not claimed resolved by this editor change.
- `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` — PASS on the final implementation, 9/9 checks, 75.48 seconds.
- New live GUI gestures and user visual acceptance remain open. No new listening or physical-hardware verification is claimed; earlier D63 acceptance applies to the earlier implementation.


## Proposed follow-up: per-articulation colours — 2026-11-07

Status: approved in this chat ("si vai", 2026-11-07); implemented; build, focused checks and CTest 9/9 passed; new manual acceptance remains open.

User request: choose a colour for each articulation directly on the Articulation Split node and automatically use it for that articulation's piano-roll spans.

Proposed UI and acceptance:

- Add one 24-pixel colour swatch before the Articulation name field on each Split row, under a `Colour` caption. Grow the node by 28 logical pixels so existing fields, Advance, Skip first note and output pins retain their space. Reuse ComposerStyleKit styling and the existing application colour chooser with OK/Cancel; one confirmation is one undo step, cancellation changes nothing.
- Left-click opens the chooser; the swatch context menu provides `Use track colour`. Until a colour is chosen, use the owning track's colour, preserving existing projects. Commands for choosing/resetting a row colour must also be available through the existing registry, Actions/Commands and assignable keys, with live tooltip bindings and context availability in docked/detached rack editors.
- A confirmed colour immediately updates every existing and newly drawn piano-roll span targeting that articulation. Keep configured-default spans subdued and retain the established selected-direction fill/outline. Do not colour note rectangles or change playback.
- The colour belongs to the articulation on the Split, not to individual directions. Renaming or removing an earlier row must preserve the remaining rows' colour ownership. Save/reopen, rack duplication and rack presets preserve chosen colours; old state without colours inherits the track colour. Keep the existing schema and model/history.
- Verify chooser confirmation/cancellation and undo/redo, row deletion/undo, save/reopen and preset/duplicate preservation, old-project fallback, and real-component node/lane snapshots. Live GUI and listening remain separate evidence.

Expected scope: rack row model/session APIs and removal lifecycle; rack editor rendering, layout and chooser integration; command registry and dispatch; piano-roll span colour resolution; existing focused UI/session tests; `UI/DESIGN.md` and this spec. Reuse existing colour, history, refresh and serialization patterns; no new audio processing or dependency.

### Per-articulation colours: implementation and proof

- Stored `composerArticulationColour` as opaque ARGB metadata on each stable hidden outlet, rather than on numbered row settings or individual directions. Missing/invalid colour metadata inherits the owning track; transparent input resets the override. Reject stale/wrong node/row identities and partial alpha before mutation. Existing Tracktion state/history and rack preset serialization carry the metadata without a schema change. Row deletion and undo already move/restore the outlet itself.
- Reused the application chooser through a RackEditor callback and kit TextButtons. The node grows by 28 pixels; swatches are 24 pixels wide and retain the existing compact node-row height. Full Colour/Articulation captions remain readable. Choose/reset actions are registered per row, appear in Actions > Articulations and Commands, accept assigned keys and expose live bindings. The same NodeView handles docked and detached racks.
- Chooser confirmation captures the stable rack/node/outlet IDs and a SafePointer to the editor. Reordering/removing an earlier row while the chooser is open cannot colour another row; deleted targets fail safely. Piano-roll rows read the effective colour on refresh; held/default spans and existing selection cues keep their previous alpha/selection rules.
- Modified paths: `Source/ProjectSession.h`, `Source/ProjectSessionRacks.cpp`, `Source/RackEditor.h`, `Source/RackEditor.cpp`, `Source/Commands.h`, `Source/MainCommands.cpp`, `Source/MainComponent.cpp`, `Source/PianoRollArticulations.h`, `Tests/RackChecks.h`, `Tests/ArticulationLaneChecks.h`, `Tests/CommandChecks.h`, `Tests/ChromeAndToolsChecks.h`, `UI/DESIGN.md`, this spec and `TASKS.md`; generated snapshots are under `Specs/Assets/D63/Articulation-Colours/`. No audio processing, dependency or schema changes.
- `rtk proxy cmake --build build-tracktion-matched --target ComposerDAWApp ProjectSessionTests TransportTests MidiEditingTests TracktionProbe --parallel 4` — PASS. Existing deprecation warnings remain.
- `rtk proxy build-tracktion-matched/ProjectSessionTests_artefacts/Debug/ProjectSessionTests --d63-lanes /Users/arcy/Documents/ChatGPT/DAW/Specs/Assets/D63/Articulation-Colours` — PASS. Covers legacy fallback, row command availability/live bindings, chooser callback cancellation/confirmation, repeated-colour no-op, undo/redo/reset, stable targeting across earlier-row removal and undo, rename, stale/partial-alpha rejection, swatch refresh, new-ID rack preset copies and save/reopen; lane pixel assertions verify distinct row colours on existing spans. Native chooser interaction itself is reused, not manually verified by the callback test.
- Real JUCE [Split node](Assets/D63/Articulation-Colours/D63-compound-sends.png), [expanded piano roll](Assets/D63/Articulation-Colours/D63-expanded.png) and [minimum window](Assets/D63/Articulation-Colours/D63-minimum-window.png) were inspected against the approved written proposal. Captions/fields stay complete; matching blue Legato and ochre Staccato appear on the node and spans. This is component-render evidence, not live GUI acceptance.
- Diagnostics remain: the focused runner exits 0 but prints JUCE String/native-menu assertions, a CoreMIDI diagnostic, ID-remap messages (`Dangling ID found: 0`) and Tracktion's duplicate ConnectedNode-ID assertion during the preset/save-reopen fixture. These diagnostics were not fixed or established as pre-existing by this colour-only change; a passing metadata check does not establish audible preset playback correctness.
- Full-suite runs exposed the existing exact command-count and menu-shape assertions: updated 317 to 349 for the 32 new row-colour actions, and extended the menu check to retain the twelve lane actions plus sixteen choose/reset submenus with live bindings and context availability. The snapshot helper now truncates existing files before writing so repeated renders replace the PNG instead of appending another image. Final focused checks and regenerated snapshots passed after these harness corrections.
- `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` — PASS on the final implementation and harness, 9/9 checks, 79.52 seconds.
- Manual acceptance remains open: native chooser OK/Cancel/Escape and context-menu reset, docked/detached interaction, immediate visible updates and user visual acceptance. No new listening or physical-hardware evidence is claimed. Retain the D63 follow-up line in `TASKS.md` until this acceptance is met.

## CC1 reset by generated keyswitches — 2026-11-07

Reported with Kontakt 7 / Cinematic Studio Strings in `Examples/Articulations-repaired.composer`: Staccato remains Sfz despite a changing Modulation CC1 lane. User supplied and saved the reproduction project; inspected read-only. Its updated clip contains CC1 127 at beat 0, 93 at 0.75, 15 at 12, and 127 just before beat 16; directions alternate Legato/Spiccato at beats 0/4/8/12. Both Split outlets merge into Kontakt, with 150 ms Legato advance, Skip first note enabled, and zero Spiccato advance.

Evidence: the installed `CSS Manual.pdf`, page 7, defines Staccato keyswitch velocities 97–127 as Sfz. The generated F0 currently uses velocity 100. A hosted receiver regression reproduced CC1 15 arriving before F0, followed by the musical note with no CC1 restoration. CC1 is routed, not blocked; the generated keyswitch can overwrite the instrument's interpretation of its preceding modulation state.

Localized correction: remember received CC1 independently per outlet and MIDI channel; when generated Sends contains a note keyswitch, restore known modulation after the complete setup and before the musical note. Explicit Sends CC1 (or Reset All Controllers) takes precedence. Never invent a modulation value when none was received. Preserve original input events, per-row advance, ordered Sends, note-off ownership and timing. Seed known modulation during the existing clip chase; use fixed storage and include the extra event in the existing atomic capacity preflight.

This does not densify controller curves or alter the user's project/plugin state. Existing controller playback emits authored MIDI points; linear visual joins do not imply newly generated intermediate controller events. Listening with actual Kontakt/CSS and continuous controller interpolation remain separate evidence/scope.

Verification and review:

- Before the product edit, `rtk proxy build-tracktion-matched/ProjectSessionTests_artefacts/Debug/ProjectSessionTests --d63-playback` failed the new hosted-receiver assertion: `restore current lane modulation after generated F0 before musical attack`. A prior diagnostic run confirmed authored CC1 values 127/15 reached the host, with 15 ordered before F0 velocity 100 and no CC1 after it. Removed diagnostic printing from the permanent regression.
- After the fix, the focused playback runner passed. Added cases cover unknown modulation (no invented CC), independent channels, explicit Sends CC1 priority without duplicates, Reset All Controllers invalidation, values received during bypass, prior-controller reconstruction on locate, and overflow preflight counting the restoration event before publishing any setup. The hosted render covers merged Split outlets, directed parts and mixed row advances. Existing advance/chase, Sends, original note-off ownership and lifecycle checks are retained.
- Main-agent high-reasoning review: the new state is a fixed 16 × 16 integer array, owned by the same processing/reset lifecycle as the existing `sent` and route arrays. UI edits do not mutate it. Only received/output controller state and the existing clip-chase traversal update it; consumed selector messages are excluded. No new timeline pass, ValueTree access, heap allocation, lock, I/O, GUI call or network work was added to the audio callback. The extra MIDI message uses the current Sends timestamp/outlet/channel and is included in the existing bounded capacity preflight. Explicit Sends CC1/121 prevent automatic restoration; unknown state does not emit an event.
- Modified production path: `Source/RackPerformanceNodes.h`. Regression path: `Tests/ArticulationSendsChecks.h`. Tracking: this spec and `TASKS.md`. The user's example project and Kontakt state were only read; no production UI, schema, dependency or controller-point data changes were made.
- `rtk proxy cmake --build build-tracktion-matched --target ComposerDAWApp ProjectSessionTests TransportTests --parallel 4` — PASS (Debug app, session and transport harnesses).
- `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` — PASS on the final implementation, 9/9 checks, 78.16 seconds.
- Native Kontakt/CSS listening and GUI validation remain open. The installed manual plus captured MIDI prove the identified ordering/reset mechanism; the hosted receiver is not an audition of CSS. Existing non-fatal JUCE/native-menu and ID-remap diagnostics remain separate and are not claimed fixed.


## Proposed replacement: explicit Sends velocity — 2026-11-07

Status: IMPLEMENTED AND USER ACCEPTED (2026-11-07). After the automated checks and real-component snapshot, the user confirmed "La velocity funziona" in the running Kontakt/CSS workflow. The separately reported stale-direction and interpolation issues are tracked below and in D28. Supersedes the CC1-restoration approach above and the earlier exclusion of V syntax. The user rejected automatic controller restoration and confirmed one keyswitch velocity per Sends row, independent of musical-note velocity.

- Extend the existing Sends field with one optional case-insensitive `V1`–`V127` modifier, anywhere in the comma-separated list: `F0,V50`, `F0,CC1:23,CH2,V50`. It applies to every generated note keyswitch in that row; without V use the existing 100. V0 is invalid because a zero-velocity MIDI note-on is a release. Duplicate, malformed or out-of-range modifiers reject the whole edit without losing the previous value. A modifier without a message remains invalid.
- Physical musical notes, piano-roll notes, their velocities and their releases remain unchanged. Trigger matching, Sends order, channel/outlet ownership, Advance and immediate live selection retain their existing contracts.
- Remove the automatic CC1 memory/restoration code and its special cases. No plugin-specific interpretation of MIDI. Explicit CC entries remain available in Sends; controller lane playback is handled independently by D28.
- UI proposal: reuse the existing growing Sends text field, captions, status errors and keyboard editing; extend help and accessibility text to explain V as keyswitch velocity only. No new widget or separate velocity column.
- Preserve project/preset data, stable outlet identity and undo/redo. Existing Sends without V retain velocity 100. Do not edit the user's example or Kontakt state.
- Proof: parser and text round-trip checks, boundaries and atomic rejection; captured MIDI for live selection and clip attacks with CH/V/compound Sends, verifying keyswitch velocity and unchanged musical-note velocity, no injected CC1, ordering and overflow. Build and relevant CTest suites; actual Kontakt/CSS listening remains separate.

Written UI proposal for approval: this section. Implement and verify this task before starting the controller interpolation follow-up.

Implementation and evidence (2026-11-07):

- `Source/ArticulationSends.h`: bounded optional row-wide velocity, default 100, equality/publication and canonical text support; at most 16 messages plus CH and V. Explicit V100 canonicalizes to the existing default. The existing text property persists the sequence, with no schema change or parallel model.
- `Source/RackPerformanceNodes.h`: generated note-on uses the immutable Sends snapshot's velocity. Removed all CC1 memory, chase seeding, restoration and additional-event accounting. Musical note-on/off, channel and source/outlet tagging remain on their original paths. Main-agent real-time review: the added value is a scalar in the existing lock-free configuration snapshot; no new allocation, lock, model access or I/O in the callback, and generated-event capacity is unchanged.
- `Source/RackEditor.cpp`: extends the existing text-field help/accessibility description with V1–V127, default 100 and musical-velocity independence. Existing action/keyboard editing paths are reused.
- `Tests/ArticulationSendsChecks.h`: checks grammar boundaries, duplicate/malformed modifiers, canonical round trips, max messages with both modifiers, live multi-keyswitch velocity, explicit Sends CC1, unchanged played note/channel/releases, hosted clip keyswitch V50 versus musical velocity 100, no automatic CC1 after setup, mixed Advances, undo/redo, document and rack-preset persistence, row removal undo, coherent concurrent publication and existing atomic overflow behavior. Default legacy velocity 100 remains checked. Replaced tests of the rejected CC1-restoration behavior.
- `Tests/RackChecks.h`: accepts a complete V50 sequence through the real editor and rejects V128 while preserving the previous value and showing the grammar error.
- `rtk proxy cmake --build build-tracktion-matched --target ComposerDAWApp ProjectSessionTests TransportTests --parallel 4` — PASS. After strengthening final test assertions, rebuilt ProjectSessionTests — PASS.
- `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` — PASS, 9/9 checks, 78.25 seconds.
- `rtk proxy build-tracktion-matched/ProjectSessionTests_artefacts/Debug/ProjectSessionTests --d63-lanes /Users/arcy/Documents/ChatGPT/DAW/Specs/Assets/D63/Sends-Velocity` — PASS. Inspected `Specs/Assets/D63/Sends-Velocity/D63-compound-sends.png`: full V50 text fits, node grows, aligned captions and all other row controls remain visible. This is a rendered production component, not native gesture or user visual acceptance.
- The snapshot harness still prints CoreMIDI, JUCE String/native-menu, dangling-ID and duplicate ConnectedNode-ID diagnostics noted by the previous follow-up. They are not fixed by this change; passing checks do not prove audible preset correctness. No app launch, physical keyboard measurement or actual Kontakt/CSS audition performed. The user's example and plugin state were not changed.
- Controller interpolation and bend editing are approved but remain the separate queued D28 task; this implementation does not generate controller ramps. User confirmation of velocity behavior is recorded above; remaining defects have their own TODO entries.

## Stale playback after direction edits — 2026-11-07

Status: IMPLEMENTED; automated regression/build/full suite passed, user runtime acceptance remains open. The user confirms that explicit Sends velocity works in the app, but reports a deleted Staccato segment at bar 2 still playing. The accompanying CC1 ramp issue remains the approved D28 interpolation task; controller interpolation is not implemented by this localized fix.

Read-only inspection of the saved `Examples/Articulations-repaired.composer` confirms there is no direction at beat 4 (bar 2); remaining directions are Legato at beats 0 and 8, and Spiccato at beat 12. The display and persisted data agree.

Cause: the build-local MidiClip articulation hooks invalidate the cached MIDI list and notify clip observers, but never request Edit::restartPlayback. Native Tracktion recognizes NOTE/CONTROL tree changes for graph rebuilding, not Composer's articulation container/items. The immutable direction snapshot and read-ahead timeline can therefore remain stale in an already allocated playback graph. Offline render and reopen create fresh graphs and cannot alone prove this path.

Correction: extend the existing build-local MidiClip hooks in `cmake/TracktionMidiSafety.cmake` to call Edit::restartPlayback after articulation container additions/removals, direct direction insertions/removals and direction property changes. Tracktion coalesces the rebuild on its existing message-thread timer. Undo/redo uses the same listener path. Keep existing graph replacement, read-ahead cancellation and held-note ownership mechanisms; no callback allocations, locks, model reads or plugin-specific messages added. Do not modify the pinned dependency checkout or user example.

Regression in `Tests/ArticulationSendsChecks.h`: allocate and process the actual hosted-device graph, delete a future Staccato without reopening or changing notes, require a graph rebuild and inspect received MIDI at the next musical attack. Raw Tracktion undo/redo must also rebuild, without ProjectSession's explicit undo restart masking a listener omission. Before the product change, focused D63Playback failed with `D63 live edit: deleting a direction rebuilds the already allocated graph`.

Focused post-fix proof: D63Playback exits 0. The original failed assertion now passes, as does captured C0/Legato before the next musical note after deleting the future F0/Staccato. Undo/redo rebuild checks exercise raw Tracktion history while the same context is allocated. Build of ProjectSessionTests, ComposerDAWApp and TransportTests passed after CMake automatically reconfigured the generated sources. The focused harness still logs CoreMIDI, JUCE String/menu/component assertions and dangling-ID diagnostics; these are not fixed or claimed new by this change. `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 9/9 in 81.72 seconds on the final build.

Main-agent ownership review: only message-thread ValueTree change handlers request the existing asynchronous, coalesced Edit playback restart. Direction mutation stays in Tracktion history. Immutable graph snapshots and the existing graph replacement lifecycle remain the only audio-thread view of articulation data. No new callback state, lifetime sharing, lock, allocation or I/O is introduced. The regression callback captures its build counter by shared ownership so failure cleanup cannot leave a reference to destroyed stack state. No actual Kontakt/CSS listening or native GUI acceptance of this fix has been performed.

## Wave 0 user acceptance — 2026-11-09

Asked whether both open D63 fixes had been verified in the app (playback refreshed after deleting/editing a direction; per-articulation colours with chooser OK/Cancel, reset, docked/detached rack), the user answered "Entrambi OK". This records user-reported acceptance of the stale-playback fix and per-articulation colours; both TODO lines are removed from TASKS.md. No new automated run, listening measurement or hardware evidence is inferred. The spacing/note-snap follow-up's live GUI acceptance is not covered by this answer.
