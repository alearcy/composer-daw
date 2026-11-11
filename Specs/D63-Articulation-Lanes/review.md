# D63 parent review

2026-11-06. Review performed by the main agent at the user's request; no further delegation. Scope is the approved D63 implementation, including its newly approved opaque-plugin boundary. The review follows behavior and ownership across actual source nodes, generated graph TUs, native transforms/generation, Split/outlet processing, model mutations, persistence and editor dispatch.

## Reviewed invariants

- One Split per track is checked centrally across rack slots and imports, including bypass/disconnection. Rejections precede musical/history mutations and reach the existing status pipeline.
- Part trees remain the musical authority. Target/row owner UUIDs plus exact ownership references prevent raw-ID reuse or foreign-document collisions from rebinding unavailable directions. Batch and lifecycle edits preflight the effective target timeline before writing; schema and atomic save ownership remain unchanged.
- Original attacks carry typed positions before source reconstruction retimes the outgoing MIDI. Native generated attacks carry their generated beat. Directed-part precedence does not add generator voices. The Split retains each attack's route and source until its release; per-message outlet tags survive host sub-block merging.
- Snapshot ownership stays with the graph. Audio callbacks read bounded numeric data; they do not traverse ValueTrees or resolve string IDs. Raw snapshot pointers are consumed only within freshly fed/current sub-blocks. Mutable route state is audio-owned and is not copied from a running graph during preparation.
- Opaque external processing cannot guess ownership. Static topology checks follow MIDI cables; the callback boundary also blocks directed messages that have not yet crossed their target Split. Ordinary live input and already routed instrument-bound messages remain available. A message-thread error stops transport and preserves musical/routing data. The error flag follows the application's existing single-active-document lifetime and is cleared at document replacement.
- Cleanup capacity was checked across both current-block discontinuities and deferred cleanup. Old releases precede reconstructed attacks when they fit. New ownership is blocked only when cleanup already remained pending from a prior block, preventing unbounded accumulation. The feed moves its sole input MIDI buffer; cleanup merges move input messages to avoid new heap-message copies in those paths. Capacity errors are reported outside the callback.
- Editor gesture previews do not write the model. A completed edit/batch has one undo transaction; Escape has none. Selection/clipboard dispatch follows articulation focus while native text editing keeps command-context protection. Visibility, fold and scroll are saved view state. The row area remains bounded at the minimum window size.

## Corrections and verification

The parent review corrected per-message outlet routing, original source identity on release, rebuild queues, stop cleanup, generated-context precedence, macro/base default resolution, MIDI payload slicing in graph buffers, opaque-plugin fail-closed behavior and deferred cleanup bounds. Regression checks exercise these owning paths, including a real PluginNode external boundary, offline graph chase/render and synthetic component gestures. Layout/menu expectations were updated to read the new band geometry.

Final production build passed. CTest passed 9/9 in 77.17 seconds; commands are recorded in tasks.md. No unresolved correctness finding remains in the reviewed native path. Real JUCE snapshots are under Specs/Assets/D63. Source dependency checkouts were not changed; the linked-object payload audit excludes stale unlinked build objects.

## Compound Sends review — 2026-11-06

The main-agent high-reasoning review traced editor/state, bounded parser, immutable publication, setup admission, MIDI emission and outlet routing. Tracktion LockFreeObject uses only atomic-flag try_lock/unlock on the single audio reader. Configuration allocation and retirement run on the writer; the constructor primes the fallback before concurrent access. No snapshot pointer escapes its block scope. Row/route state stays audio-owned and plugin lifetime remains graph-owned.

Capacity admission counts complete expanded sequences in actual timestamp order and checks again after owned-release cleanup. On failure, attacks are removed rather than emitting partial setup. Per-destination-channel state prevents another channel suppressing setup. Musical channel, velocity, attack context and note-off ownership remain unchanged. Imported invalid text is retained and fails closed, with reporting outside the callback. Legacy XML numeric strings are read correctly. Row removal moves the entire property; preset, document and history machinery are reused.

Production targets built and full CTest passed 9/9 in 75.85 seconds. New checks include real Split/outlet bytes and order, concurrent publication, saturation, invalid imports, legacy/persistence/history and compound original-attack/Advance behavior. The final accessible-description refinement rebuilt the app/tests and passed the real-component UI/snapshot check. No unresolved correctness finding remains in this extension's reviewed paths. No dependency checkout was changed.

## Immediate live selection review — 2026-11-06

Reviewed by the main agent without delegation. The existing live match path previously consumed a trigger and changed current while Sends expansion was conditioned on a later musical note-on. The correction represents an explicit physical selection as a setup-only Item within the same bounded, preallocated audio-owned vector. It reuses the immutable configuration and the existing expansion; no parsing, allocation, locking, GUI access or mutable ValueTree reads were added to the callback. The marker does not escape as MIDI and does not acquire musical note ownership.

Both capacity preflights account for forced repeated selections and exclude the internal marker from actual MIDI count. Invalid/overflow paths discard setup markers along with attacks, preserving existing release cleanup. The explicit configured channel and original trigger timestamp are used, with no clip Advance applied to physical input. Matching key releases stay consumed; held musical notes retain their prior row. Part provenance and known clip sources retain existing attack timing, and bypass continues to pass the raw key. The stopped-transport real PluginNode/Split/outlet/ExternalPlugin test verifies receipt of the selector without a musical note. The original failing regression passed after the correction; focused D63Playback passed 1/1 in 8.74 seconds. Physical keyboard/CSS visual confirmation remains pending.

## Remaining manual evidence

Immediate-live correction final verification: production app and all relevant harnesses built; full CTest passed 9/9 in 75.72 seconds. Dependency checkouts remain unchanged. No unresolved correctness issue was found in the changed live-selection/emission path; physical keyboard/CSS visual acceptance remains pending.

User visual agreement and GUI gestures, listening through intended instruments/external MIDI, physical timing, device changes on hardware and allocator-instrumented real-time profiling remain unverified. Existing JUCE debug assertion chatter and deprecation warnings in the broader harness are not a claim of warning-free or real-time acceptance. The current six-tool toolbar is retained; the preview's extra Articulations toolbar caption is represented by the existing Actions/Commands surfaces and remains an explicit visual acceptance item.


## Skip-first Advance review — 2026-11-07

Main-agent high-reasoning review, without delegation. Traced the row setting through the existing ValueTree/undo/preset machinery, feed timeline construction and sustained reconstruction, musical overlap tracking, Split scheduling, retained routes, note releases and registry/UI dispatch.

- Original musical onset/end seconds are numeric fields on the feed event. Read-ahead and chased output timestamps never determine overlap. Fixed per-channel/per-row state distinguishes strictly earlier overlapping attacks from equal-time chords and exact-boundary adjacency; backwards loop time clears the phrase. Musical attacks on a different row clear that channel previous-row phrase.
- The per-note effective sample Advance is retained with its route until release. Checkbox/Advance/selector changes do not retime a held release. Very short transitions are capped at elapsed phrase time, preserving the initial unadvanced attack before its transitions.
- Reset/rebuild replay seeds numeric phrase state from the existing graph-owned source timeline, with a bounded 512-entry cache for sustained-note classifications. Rebuild replay prefers retained held-note row ownership over edited selectors/directions. An added regression changes the selected row and direction while the first note is held, rebuilds at a queued transition boundary, and requires the new row attack to remain on time. No graph preparation reads mutable audio-owned history.
- No ValueTree traversal, dynamic strings, allocation, new lock, I/O or GUI work was added to processing. Phrase arrays, resumed annotations and note ownership are preallocated; annotation/route capacity failure uses the existing overflow/error and release-cleanup path. As before, seek/rebuild catch-up scans the immutable source timeline; allocator instrumentation and worst-case large-edit start-time profiling are not claimed.
- Row removal moves/clears the option in the same undo transaction. Missing properties default off. Existing document/preset persistence is reused without a schema bump. Sixteen appended command IDs leave existing IDs unchanged and provide explicit row targets, contextual availability, Commands search and assignable bindings. Checkbox tooltips read live bindings and the existing kit draws the control.
- The real-component snapshot matches the approved written proposal: a full `Skip first note` checkbox immediately after Advance, with the node widened 134 logical pixels. The snapshot writer now truncates its old PNG before writing, avoiding stale first-image display from appended PNGs.

Verification results and remaining manual evidence are recorded in the extension section of D63. Native input timing and advance eligibility are preserved; intended-library listening and physical/allocator evidence remain user acceptance work.

Skip-first final evidence: production app and all harnesses built; full CTest PASS 9/9 in 76.38 seconds. The final live-shortcut hint refresh rebuilt app/tests and passed ProjectSession + D63Lanes 2/2 in 30.71 seconds, including explicit remapping. No unresolved correctness finding remains in the reviewed extension; intended-library listening, user GUI acceptance and real-time instrumentation remain pending.


## User acceptance closure — 2026-11-07

The user confirmed all explicitly listed remaining functional/manual checks ("ho verificato e funziona tutto"). D63 is complete and removed from TASKS.md. Historical pending manual-acceptance statements above are superseded; measured hardware timing and allocator profiling remain outside the evidence claimed. No source change or new automated test run accompanies this closure.
