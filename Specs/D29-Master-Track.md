# D29 — Master track

Status: implemented and automatically checked on 2026-10-27. Waiting for the composer's GUI and listening acceptance. No GUI gesture, listening, latency/PDC or hardware check was performed here.

## Scope

The composer asked for a master track plus pinned output channels in the sequencer:

- Add a master track.
- Pin the master track and the FX tracks at the bottom of the sequencer.
- The master has no record button.
- The master has no sends, only outputs.
- The master hosts effect plugins but no virtual instrument.
- The master has a MONO button to listen in mono.

Interview decisions (2026-10-27, all confirmed before implementation):

1. The master is a real Tracktion channel with role `master`, not a plugin chain on Tracktion's master volume plugin, so identity, plugins, undo and persistence stay in the document (`1a`).
2. A document without a master gains one when it opens, together with routes into it, in one step and marked modified until saved (`2a`).
3. Channels with an explicit audio-interface output bypass the master; only routed channels are summed (`3a`).
4. The pinned rows are a fixed block at the bottom of the sequencer, always visible while the music scrolls (`4a`). Pinned channels are outside folders.
5. Bus channels are pinned before the FX returns; a folder's bus channel stays where its folder is; folders themselves keep their place (`5`).
6. Master row keeps panic-free mute, pan/width/trim, fader, meter, effects and output, and the composer can colour it; its MASTER chip names it, so it shows no track name and cannot be renamed; no record, monitor, MIDI input, sends or instrument slot (`6`).
7. MONO is an equal-gain fold `(L+R)/2`, applied after the master fader and before the master meter, saved with the document and undoable (`7a`).
8. The master has mute only: no solo (`8`).
9. The master cannot be deleted, is excluded from `Traccia N` numbering, and remains a selectable identity (`9`).
10. The D25 channel strip shows the master limits (`10`).
11. Names and undo transaction labels are English (`11`).
12. Unsupported master actions are inhibited rather than offered with an error (`12`).

## Implementation

### Model

- `Source/TrackRouting.h`: role `master` (`composerTrackRole = "master"`), label `MASTER`, `acceptsSends` false for FX and master, and the pinned helpers `isPinned(role)`/`pinnedRank(role)` (bus 0, FX 1, master 2).
- `Source/ProjectSession` — one master per document:
  - `masterTrackName`, `masterTrackIdentity()`, `hasMasterTrack()`, `masterCreatedForDocument()`, `masterMono()`/`setMasterMono()`, and `musicalTrackCount()`.
  - `ensureMasterTrack()` runs inside `newComposition()` and `open()` before the history is cleared: it creates the master (with its monitoring stage) and routes every channel that used the default output, or a saved `track N` route that no longer resolves, into it. The migration is therefore not undoable — it cannot be undone while routes point at the removed master — and a reopened legacy document stays modified until saved.
  - `insertChannel()` inserts every non-master channel *before* the master, so the master stays the last model channel, keeps the highest channel number and never shifts the numbers of musical channels.
  - `routeToMainOutput()` is the single "back to the main output" path (reset output, default hardware choice, folder conversion, bus disconnect); it routes into the master when one exists.
  - `deleteTracks()` refuses the master by name, `deleteTracksInTransaction()` filters it defensively, and folder creation, folder membership and `placeTrack()` refuse pinned roles.
  - `addTrack()` counts only musical channels, so `Traccia N` numbering is unchanged by the master.
- **Route identity reconciliation.** Tracktion stores a track-to-track output as `track N`, the channel's *ordinal position*, so inserting, moving or deleting a channel can silently re-point a saved route. The app therefore records the destination channel ID in the track state (`composerOutputTrack`) whenever it routes a channel, and `reconcileRouting()` re-resolves those routes by identity after every structural change (`insertChannel`, `deleteTracks`, `placeTrack`, folder bus conversion, `undo`, `redo`, `open`). A route whose destination no longer exists stays visibly unresolved and is never re-pointed; an explicit interface output is never rewritten. The folder route log stores channel destinations in the same identity form (`trackid:<id>`).
- Master guards reuse the D26 role predicates: no clips (`addPart`, `addParts`, `movePart`, `pastePart`), no instrument (`loadInstrument`), no MIDI route (`setMidiInput`, `setMidiOutput`), no record arm, monitoring or physical input, no sends (`setSend`), no folder membership. The UI never offers those actions for the master, so the composer sees them inhibited rather than refused with a dialog.

### Mono listening

- `Source/MasterMonoPlugin.h`: a project-local Tracktion plugin (`composerMasterMono`) with one boolean property (`composerMono`). It writes `(L+R)/2` to both channels through a 20 ms ramp, performs no allocation, lock or I/O on the audio thread, and is bypassed bit-exactly when it is off.
- The stage is created with the master and kept between the `VolumeAndPanPlugin` fader and the `LevelMeterPlugin`, so the master meter shows exactly what the composer hears. `setMasterMono()` writes the property inside one undo transaction; the state saves with the document and the plugin is registered in the engine behaviour's `createCustomPlugin`.
- The MONO control appears in the master header row, in the D25 channel strip, and in the master context menu, and is driven by one command.

### Sequencer

- `Source/Arrangement.cpp`: rows are still derived presentation. `rebuildRows()` appends the pinned channels after the scrolling rows in role order (bank of bus channels, then FX returns, then the master), skipping folder-bus channels, which stay with their folder row.
- The pinned block uses the same "sticky inside the scrolling content" pattern as the fixed track column: `top()` puts pinned rows at `max(normal content bottom, visible bottom − pinned height)`, `rowAt()` hit-tests the block first, the scrollable content height includes the block so the last musical row can clear it, the block is painted opaquely with the same grid and playhead, and a stronger rule separates it from the music.
- Pinned rows are not draggable, have no resize handle, and are drawn with `MASTER` (accent) / `FX` / `BUS` badges. The master header shows name, colour, mute, MONO and the overflow menu; no record, monitor, sends or VI slots. Folders, `Delete`, `Sends...` and `Group in New Folder` are disabled or absent for it.
- `Source/ChannelStrip.cpp`: the master strip keeps name, insert effects (no FX 1 instrument slot), ordinary **pan** (no stereo width), fader, meter, mute, MONO and the hardware output. Input, trim and sends sections are omitted for the master, so no placeholder row states a limit the strip cannot offer.

### Commands

`Toggle master mono` is appended to the shared registry (`command::masterMono`): category Track, no default keystroke, enabled while a master exists, discoverable in Actions and Commands search, with live bindings in the strip, header and context menu. No other user action was added.

## Validation

### Automated

Debug macOS arm64, local Tracktion 3.5.0 / its JUCE 9.0.5 submodule:

```sh
cmake --build build-tracktion-matched --parallel 10
ctest --test-dir build-tracktion-matched --output-on-failure
```

Final result: 4/4 passed (MidiEditing, ProjectSession, Transport, TracktionFeasibility) in 8.4 s. The app bundle also builds.

`Tests/MasterTrackChecks.h` (run from `ProjectSessionTests`) covers:

- one master per document, role/label read from the track state, master last in the model, and `musicalTrackCount()` excluding it;
- `Traccia N` numbering, rename undo, colour undo;
- refusals: parts, delete (single and batch), instrument, record arm, MIDI input, sends, folder membership, drag, self route;
- hosted audio-effect insert on the master, listed, removed and undone;
- mono: default off, undo/redo, stage position after the fader and before the meter, `(L+R)/2` fold measured on a rendered block, disengage, persistence across save/reopen;
- routing: musical channel, FX return and bus feed the master, `Master` label without a bus prefix, explicit route to the master, reset to the master, cycle refusal;
- migration: a document whose master track is removed from the XML opens with a new master, channels routed into it, `masterCreatedForDocument()`, modified until saved, no undo entry, and no second migration on the next open;
- pinned zone: exactly three pinned rows in bus→FX→master order, last row, after every musical row, the block stays inside the visible area and does not move when the viewport scrolls, row/selection mapping;
- command: registration, no default keystroke, search, invoke twice, user-assigned keystroke dispatch;
- channel strip: follows the selected master, no Sends section, visible MONO control toggling the fold.

Existing suites were updated for the new reality rather than weakened: D11's "empty project" now means "no musical channel, the master remains", batch deletion keeps the master, folder route restoration is asserted against the master, and the D21 graph fixtures isolate one channel per graph because a master node pulls its sibling channels in.

Rendered evidence: `--render-commands <dir>` writes `d26-channels.png`, which now shows the pinned `FX`/`MASTER` block at the bottom with the master's mute, MONO and overflow controls.

### Not verified

Audible summing and listening, MONO by ear, latency/PDC of the master chain, physical output routing, VoiceOver, minimum window, Release build and manual gestures were not performed. Debug builds print pre-existing JUCE assertions from non-ASCII string literals elsewhere in the app (`juce_String.cpp:314`) and from headless menu/window construction; they are unrelated to D29 and also appear for untouched features. The DSP specialist was not delegated: the mono fold is a bounded two-channel mix with a smoothed parameter, not a latency or sample-accurate scheduling change.

## Manual acceptance

1. Open or create a composition: the pinned block sits at the bottom with `FX` rows and `MASTER` last; scroll the music and confirm the block and its playhead do not move.
2. Confirm the master row has no record dot, no monitor, no sends and no VI slot; open its colour picker; confirm its header shows only the MASTER chip and Rename is unavailable.
3. Load an audio effect on the master and confirm it is audible after the fader; try to load an instrument and confirm the option is not offered.
4. Route a channel to a bus and a bus to the master, then delete the bus and confirm the explicit disconnect returns to the master.
5. Press MONO and confirm the master folds to mono and the meter shows the folded level; save, reopen and confirm it comes back.
6. Confirm `Delete` and the context menu never delete the master, and that `Toggle master mono` is listed in Actions with an assignable keystroke.

## Known limitation to carry forward

Because Tracktion stores a channel output as a position (`track N`), a *hand-edited* or externally truncated document can still point a route at a channel number that now belongs to another channel. Routes the app writes carry an identity record and are re-resolved, and deleting a routed bus/FX return requires the explicit disconnect, so this stays an import-corruption case rather than a normal workflow.

## Follow-up 2026-10-27 — master strip trimmed to what the master owns

The composer asked for a quieter master strip: no input placeholder, no input trim, and ordinary pan without the width knob (listening in mono is the MONO button).

- `ChannelStrip::rebuild()` skips the Input and Trim sections for the master instead of showing a disabled "Receives track outputs" row, and hides the trim stage and width knob so no orphan control remains.
- The pan/width section becomes a plain "Pan" section with the pan knob and its value for the master; hybrid, FX and bus strips are unchanged.
- Evidence: `Tests/MasterTrackChecks.h` asserts the master strip has no `Input`, `Trim` or `Pan / Width` section, that the width knob is present but hidden, and regenerates `d29-master-strip.png`, which shows Master → Inserts → Pan → fader/meter → M/MONO → Output. Full CTest still 4/4. GUI acceptance stays with the composer.

## Fix 2026-10-27 — the first pinned row was not pinned

Composer report: a new composition showed the master immediately under the musical channel, and `Examples/Tracks.composer` showed only one of its two FX returns in the pinned block — yet clicking the empty bottom area already selected the master.

- **Cause:** `Timeline::top()` treated the first pinned row as a scrolling row (`row <= pinnedStart` returned its content position). The block's first row was therefore painted and its controls placed at the end of the music list while hit testing used the sticky geometry, so the block looked shifted by one row and hit targets disagreed with the drawing.
- **Fix:** only rows before `pinnedStart` use content coordinates; every pinned row, the first included, is offset from the pinned block top.
- **Resize seam:** the last musical row's bottom seam keeps its resize handle at the content end even when the pinned block floats below it, and loses it only when scrolled content puts the block over that edge.
- **Regression test:** `checkMasterPinnedLayout` builds a real 1240×864 window and asserts, for a fresh composition and for `Examples/Tracks.composer`, that every pinned channel is a contiguous row at the end of the list in bus → FX → master order, that the block ends exactly at the visible bottom, that no pinned row falls outside it, that no scrolling row is drawn inside it, and that both example FX returns are pinned with the folder bus left in the music list. Full CTest 4/4; `d26-channels.png` re-rendered and inspected.

## User acceptance and closure — 2026-10-27

The composer used the master strip, the pinned block and the master mono fold, reported the two pinned-row
defects recorded above, then answered "perfetto" once they were fixed and asked to close the work in
progress. D29 is closed. Audible summing, listening through hardware, latency/PDC of the master chain,
VoiceOver, minimum-window and Release evidence were not performed; those limits remain as written above.
