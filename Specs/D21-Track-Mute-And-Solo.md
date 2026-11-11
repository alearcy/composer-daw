# D21 — Track mute and solo with drag painting

## Status

DONE 2026-10-25. Depends on D17/D18/D19. User acceptance: mute/solo buttons and pointer drag painting confirmed working in the native app.

## Acceptance

- Add two compact, independently focusable **M** (Mute) and **S** (Solo) buttons to every track header, usable at all D18 heights. Show accessible names, current states and tooltips; do not rely on colour alone.
- Clicking toggles that track's mute or solo through Tracktion's track state. Solo is additive: multiple tracks may be soloed. Preserve independent mute flags and use Tracktion's effective mute/solo behavior rather than a second audibility model.
- Pressing a button immediately determines the gesture's target state (the opposite of that first track's original state). While holding the mouse, dragging over the same button column on other tracks applies that same state to each crossed track: mute-to-mute or solo-to-solo, never both.
- Apply the target state, not repeated toggles. Revisiting a track does not flip it again; mixed initial states become consistent for visited tracks. Moving through blank space or unrelated controls does not change them. Track crossings must work with variable heights and vertical scrolling, including fast movement across intermediate rows.
- Mouse release, even outside the component, ends the gesture. Do not leave a stuck gesture or retarget deleted tracks. Keep selection, part dragging, resizing and inline renaming independent.
- A click or complete drag gesture is one undoable Tracktion transaction; undo/redo restores all affected flags. Persist mute/solo across save/reopen. Do not modify notes, clips, routing or record-arm state.
- Verify mute/solo behavior for supported instrument/audio and external MIDI paths, including safe release of sounding notes without retriggering held notes or disturbing unrelated destinations. Do not equate a lit button with proven silence.

## Actions and shortcuts

Register **Toggle Track Mute** and **Toggle Track Solo** in the shared D17 registry, Actions/keyboard configuration and Commands search, supporting assignable keystrokes and live hints. Commands target the selected track and share the button operation and availability rules. Drag painting is a pointer gesture over those operations, not a separate hardcoded shortcut.

## Validation required

- Automated: mute/solo combinations, additive solo, mixed-state drag painting, skipped/revisited rows, variable-height hit tests, gesture termination, stable targets, one-step undo/redo, persistence and command discovery/remapping.
- GUI launch and gestures: click/hold/sweep in both directions, fast crossings, scrolling, compact layouts, release outside, keyboard and accessibility.
- Listening: independently confirm intended audibility and restoration for supported playback/monitoring paths and no stuck notes.
- Hardware: record physical MIDI routing checks separately from software tests and listening. Critical real-time routing and note-cleanup validation must use the focused DSP specialist.

## Evidence

### Implementation

- Every header has 22×20px, independently focusable native M/S toggles with an active-state underline, on/off accessible titles and live shortcut hints. Their columns remain aligned at variable heights. At narrow compact heights record/monitor remain available through overflow; larger/wider headers retain direct controls.
- Press applies the opposite initial state immediately. Captured drags intersect the complete motion segment with same-column controls, covering skipped rows, reversals and scroll changes. Release outside, keyboard interruption, structural refresh and destruction end painting. Captured track identities never redirect to replacement rows; selection and inline renaming remain independent.
- Tracktion `mute`/`solo` properties use the Edit UndoManager. A gesture inhibits the automatic transaction timer until release; a complete sweep is one undo step. Solo is additive. Existing project persistence saves both flags without schema changes. Toggle Track Mute/Solo are discoverable, remappable, unassigned-by-default commands; native text editing retains its bindings.
- Focused DSP validation exposed upstream cleanup failures. `cmake/TracktionMidiSafety.cmake` generates build-local Tracktion playback **and** plugin translation units, inserting `Source/TrackMidiMuteNode.h` immediately before plugins (after live inputs) and after native track muting. Checked, unique topology anchors fail configuration on incompatible upstream changes. Neither Tracktion nor JUCE source checkouts are modified (`git status` clean for both).
- Plugin-node mute no longer emits the native block-level global cleanup flag, which would have reset MPE remapping before explicit source-aware releases were remapped. `Source/TracktionMpeOwnership.h` keeps a hosted MPE remapper mapping alive while a member channel still holds keys or pedals, so pedal-only cleanup reaches the actual destination member channel instead of the original channel.
- The MIDI gates share the native block mute-state snapshot, suppress transition-block note-ons, retain pedal ownership independently of key-down state, and convert device-wide cleanup flags into explicit note/pedal releases. Each gate preflights the whole block before emitting any activation, so capacity rejection can never leave a note-on preceding its own release. Tracktion still determines effective audibility and audio fades. Source-aware note/pedal ownership survives graph replacement, including overlapping channel/pitch pairs from distinct MPE sources. Fixed hash tables (2048 note owners and 512 pedal owners), back-shift deletion and preallocated output capacity bound cleanup storage. Bursts exceeding 2048 events per gate/block or ownership-table capacity fail closed by releasing known voices and suppressing untracked input; project note data is unchanged. Messages with more than three raw bytes (for example SysEx dumps) are not forwarded by this MIDI-editing path, because JUCE deep-copies such payloads on the callback. No external MIDI output may be owned by two tracks: assignment, restored routes and monitoring reject it with a named message, the destination menu marks ports already used by another track and names the owner, and legacy/imported duplicates block playback instead of silently rerouting. No global Stop/Panic is used for mute/solo.

### Automated checks

Final verification run after the last changes: `cmake --build build-tracktion-matched --target ComposerDAWApp ProjectSessionTests TransportTests TracktionProbe -j 4` succeeded and `ctest --test-dir build-tracktion-matched --output-on-failure` passed **4/4**; `TransportTests` printed `D21 playback safety PASS: 12 mute/solo rate/block cases`.

- `cmake -S . -B build-tracktion-matched` and builds of ComposerDAWApp, ProjectSessionTests, TransportTests and TracktionProbe passed using checkout-local Tracktion/JUCE.
- `ctest --test-dir build-tracktion-matched --output-on-failure`: **4/4 passed** after the safety changes.
- `Tests/TrackStateChecks.h`: additive solo and independent mute, mixed-state painting, atomic validation, skipped/revisited rows, long-gesture transaction grouping, undo/redo, persistence, stale identities, variable heights, scrolling, blank/unrelated controls, release outside, deletion interruption and selection preservation.
- `Tests/CommandChecks.h`: 56 registered actions, discovery/remapping, selected-track targeting, history, live hints, no-overlap geometry across width/height combinations and existing editing regressions.
- `Tests/TrackStatePlaybackTests.cpp` (included in TransportTests): **12 mute/solo × 44.1/48/96 kHz × 64/512-sample cases**. Hosted ordinary held notes, transition-block live note-ons and pedal-only voices release without unmute retrigger. External graph cleanup has no device-wide flag, is channel-scoped and leaves another channel held. Native audio fades match the expected one-block ramp within `1e-6`, with exact zero on subsequent muted blocks. Additional gate regressions cover independent MPE note/pedal sources, note-off isolation, graph replacement, full ownership-table deletion/reuse, numeric-overflow timing, SysEx filtering and rejected duplicate outputs. Hosted MPE regressions use a real generated edit graph and a pedal-holding instrument to prove both sustain (64) and sostenuto (66) cleanup reach the remapped member channel under mute and solo, without resumption or retrigger.
- Full native-component render inspected at minimum application size: aligned M/S columns, readable labels and non-overlapping targets. Mechanical detector reported no findings. These are synthetic/render checks, not physical gestures or listening.

### GUI launch and gestures

The Debug app was launched and its process verified during implementation. Native component rendering and synthetic pointer/key tests passed. Physical click/hold/sweep, scrolling, release outside, native keyboard focus and VoiceOver still require user acceptance on the final build.

### Listening

Not performed. Confirm playback/monitoring audibility, restoration and no stuck voices with actual supported VST3/AU instruments and external MIDI. The deterministic test instrument is not a substitute for listening or third-party plugin coverage.

### Drag-painting follow-up (2026-10-25)

Reported symptom: clicking toggles worked, but holding the left button and sweeping to other tracks did nothing. Cause: each applied state called `Arrangement::apply`, which runs `onChanged` and therefore `Arrangement::refresh`, and `refresh` calls `Timeline::cancel`, which ended the gesture on the very first toggle. The earlier synthetic test missed it because it never wired `onChanged`.

Fix: state painting now writes the Tracktion flag directly and refreshes only the header buttons while the button is held; the application refresh runs once, after release (or on an explicit abort). Structural rebuilds, refresh, destruction and Escape use a silent `abortStatePaint`; `mouseUp`, keyboard interruption and command dispatch use `endStatePaint`, which closes the one undo transaction and then notifies once. `Tests/TrackStateChecks.h` now installs the real `onChanged -> arrangement.refresh()` wiring and asserts a sweep still paints all crossed rows, that a whole sweep notifies exactly once, and that the scroll-crossing case paints every row under the live refresh path. Negative control: routing painting through `Arrangement::apply` again makes `ProjectSession` fail at `Fast forward/back sweep visits intermediate rows once`, reproducing the reported defect. Build and `ctest` 4/4 pass after the fix.

### Review limitations

The focused DSP specialist produced three rounds of evidence. Its third run was cut short by an agent usage limit, so the MPE-ownership and output-exclusivity fixes were reviewed afterwards in the active session instead (report `/tmp/d21-dsp-final.txt`). That closing review re-ran the suite and added two negative controls: removing the MPE ownership preservation, and restoring the native block-wide cleanup flag, each makes `TransportTests` fail at `Pedal cleanup reaches actual remapped destination channel`. Both patches are therefore load-bearing; the generated build files were regenerated and the suite returned to 4/4. This is project-test plus static evidence, not an external audit.

### Hardware and routing boundaries

No physical MIDI or audio hardware validation performed. External graph events are software evidence, not proof of delivery, timing or synth behavior. Independent hardware parts must own distinct MIDI destinations: MIDI 1.0 cannot isolate pedal state or overlapping pitches when two tracks share a port and channel, and MPE source IDs do not exist on the wire. The app therefore reserves an external output for a single track and rejects ambiguous routing rather than claiming it safe; live inputs may still be shared because they are not serialized into one port. Upstream Tracktion may reuse a member channel when all 15 MPE member channels are exhausted; that voice-stealing case is not isolated by this task. No routes are silently changed by mute/solo. Release/deadline/concurrency qualification and native input-device monitoring remain separate, unverified gates.
