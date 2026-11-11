# D22 — Track colours inherited by parts

## Status

DONE 2026-10-25 — user acceptance: "ok, chiudi task" (accepted D22 including the piano-roll note/velocity follow-up). Depends on D11/D12/D17/D18/D19.

## Acceptance

- Add **Track Colour...** to the track context menu, targeting the clicked track. Offer a colour picker/palette and **Reset Track Colour** to return to the established default.
- Show the chosen colour on the track header and use it for all parts on that track, including existing, newly created, recorded, imported, duplicated and pasted parts. A part moved to another track adopts its destination track's colour; no separate per-part colour override in this task.
- Preserve readable names, note previews, keyboard focus, selected-part outlines, recording previews and mute/solo state across light/dark choices. Colour identifies the track without replacing existing non-colour selection/state cues. Preserve the application's ivory surfaces and established selection roles.
- Previewing/cancelling the picker must not leave unintended project edits. One accepted colour change/reset is one Tracktion undo transaction.
- Persist the colour in Tracktion-backed track/project state; older projects and missing/invalid colour values use the existing default. Undo/redo and reopen update headers and parts together. Do not recolour piano-roll note editing or change musical content/routing.

## Actions and shortcuts

Register **Choose Track Colour** and **Reset Track Colour** in D17's shared registry, Actions/keyboard configuration and Commands search, supporting user-assignable keystrokes and live hints. Commands act on the selected track; menu invocation captures the clicked track identity. Disable without a valid target. Individual colour values remain parameters of the chooser, not separate commands.

## Validation required

- Automated: per-track independence, propagation to all part creation/movement paths, stable targeting, cancellation, reset, one-step undo/redo, persistence/legacy fallback and command discovery/remapping.
- GUI launch and gestures: picker, light/dark colours, readable previews and selected/recording states, scrolling, all track heights, keyboard access and accessibility.
- Listening/hardware: not applicable. No audio behavior changes.

## Evidence

### Implementation — 2026-10-25

- Tracktion's `Track::getColour()/setColour()` already persists through `IDs::colour` with the Edit UndoManager, so no schema change. The model exposes `trackColour(target)` (effective colour), `trackHasCustomColour(target)`, `setTrackColour(target, colour)` and `resetTrackColour(target)`. Missing properties and explicit transparent/legacy values resolve to the established `defaultTrackColour` (`0xff285c57`, the existing part green). Transparent picker values are rejected before any mutation; an accepted value equal to the current one writes nothing; each accepted change/reset is one history transaction.
- The arrangement now derives every part's fill from its owning track (`trackIdentity(part.track)`), so existing, created, recorded, imported, duplicated, pasted and moved parts all adopt the colour with no per-part model. Selection keeps its outline and darkens the fill (`darker(0.3f)`); a light or dark fill switches part labels and note previews between ink and white by perceived brightness. The header adds a 4px colour strip and a 10% wash per custom-coloured row; the existing pale-green fill, 3px selection stripe, names, divider and keyboard focus are untouched, and rows without a custom colour render exactly as before (ivory).
- The track context menu adds **Track Colour...** (opens the picker) and **Reset Track Colour** (one undoable reset) before Delete Track; both are disabled for a group selection like Rename, and both carry live command-shortcut hints. **Choose Track Colour** and **Reset Track Colour** are registered D17 commands acting on the selected track (`hasTrack` availability), unassigned by default so users can bind keystrokes. The picker is a native `ColourSelector` dialog (HSV colourspace, sliders, editable top swatch, no alpha) preloaded with the current colour; **OK** applies one transaction, **Cancel**, Escape or the window close cancels — dragging in the selector only previews, nothing reaches the model until OK. The dialog captures the clicked/selected track identity at open time; selection changes while it is open cannot retarget the action. The command registry grew from 56 to 58 actions.

### Validation — 2026-10-25

- Build: `rtk proxy cmake --build build-tracktion-matched -j 4` passed (app and test binaries). No dependency checkout was modified.
- Automated: `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed **4/4** (MidiEditing, ProjectSession, Transport, TracktionFeasibility). Added `Tests/TrackColourChecks.h` (model + rendered UI) and `CommandChecks::checkColourCommands` (registry/remap/targeting/disable). Rendered verification samples pixels from component snapshots: header strips and part fills match the per-track colour, a second track stays independent, a selected part keeps its darker cue over the colour, moving a part to the destination track re-colours it (and undo restores), reset returns the ivory header and green part default, and save/reopen persists custom colours while missing/invalid stored values reopen with the default. Identity-based menu targeting, the one-step undo/redo granularity of a colour change, reset, repeated same-colour (no extra step), invalid-value rejection, stale-target rejection, group-disabled menu items and command discovery/remapping/disable-without-target are covered. The rendered arrangement is `/tmp/d22-colours.png`.
- GUI launch: the rebuilt native app started and stayed running (JUCE 9.0.5, project load OK); it was terminated after the check. The running app was not left open over any user session.
- Native GUI gestures still pending acceptance: open **Track Colour...** from the header right-click and from **Track...**; drag the selector and verify only the preview changes; **Cancel** leaves the project unchanged; **OK** recolours the header and every part in one Undo step; light and dark colours keep legible part names/note previews and visible selected-part outlines; Reset restores ivory/green; Undo/Redo and save/reopen update header and parts together; keyboard access to the menu items, picker and OK/Cancel, plus VoiceOver naming are manual checks.
- Listening/hardware: not applicable — no playback, routing, DSP or scheduling code changed. Mute/solo, recording and monitoring behaviour is untouched (D21 evidence stands).

### Design notes

`DESIGN.md` gains a "Track colours (D22)" entry: ivory surfaces remain the neutral default; a custom colour is a 4px header strip with a 10% wash, and parts reuse their track fill with the existing selection outline. The curated default green is preserved through resets and legacy projects.

### Piano-roll note and velocity colours — 2026-10-25

User request: "vorrei che anche le note e la velocity disegnate dentro la parte nell'editor midi fossero dello stesso colore della traccia". The piano roll now derives a single highlight colour from the **selected part's track** (`PianoRoll::partTrackColour`): committed note fills, their pitch labels and the velocity bars all use it, so notes inside the part match the header and the arrangement part on the same track. A selected note darkens the track colour (`darker(0.3f)`) and keeps its white label and right-edge resize marker; the pitch label switches to ink on bright fills for readability. Transient rust notes and velocity drawn while recording keep their distinct preview role. Default-coloured tracks render exactly as before (green notes, rust-free selection via darkening). No note content, gesture, marquee or focus behaviour changed.

Validation: full build passed; `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed **4/4**. `TrackColourChecks` gained rendered pixel checks: a note on a default track renders the established green, recolouring the track turns the note fill and velocity blue, clicking the note darkens fill and velocity while the white marker/label cues remain. Renders: `/tmp/d22-colours.png` (arrangement) and `/tmp/d22-roll-colours.png` (piano roll). Native visual confirmation inside the running app remains a user check.

### Closure — 2026-10-25

User acceptance: “ok, chiudi task”. D22 is closed, including the piano-roll note and velocity colour follow-up. Automated evidence remains the recorded successful build and 4/4 CTest result and the rendered pixel checks. Native picker gestures, light/dark readability inside the running app and VoiceOver were not separately exercised; listening/hardware were not applicable. No next task started.


### Selection fill override — 2026-10-28

The composer asked that every pointer-selected note show the selection colour, not only the primary note. Selected note fills now use `palette::selection`; the primary keeps its two handles, while unselected notes and velocity keep the track colour. This supersedes the earlier “selected note darkens the track colour” note. See [D35](D35-Multi-Selection-Fill.md).
