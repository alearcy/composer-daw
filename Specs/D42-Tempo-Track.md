# D42 — Tempo track with drawable tempo

Status: implemented 2026-10-29; composer acceptance 2026-10-29. Follows [D41](D41-Conductor.md): the lane shows and edits what the Conductor writes.

## Requirement (composer interview, 2026-10-29)

- A global tempo row directly under the arrangement ruler. Ruler and tempo row stay at the top while
  the tracks scroll vertically. The row collapses and resizes in height like a track.
- Gestures: click to add a point, drag one or more selected points, freehand drawing with the pencil,
  a straight line between two points.
- Segments are a step or a linear ramp to the next point (Tracktion curve 1 or 0), as D41 writes.
- The BPM scale is automatic: the project's min/max plus a margin, inside 20–300.
- Meter changes stay out of the row (D43's ruler menu is unchanged).
- Exact values: double-click a point for an inline BPM field, and a live BPM label while dragging
  with Shift for fine adjustment.
- Freehand writes one point per grid step of the arrangement grid; Alt writes a finer one.
- Height and collapsed state are saved with the project.

## Model

- Tracktion's `Edit::tempoSequence` stays the only tempo store; the lane reads `tempoPoints()` and
  every edit writes a whole map through the D41 path (`writeTempoMap`), so parts and the playhead keep
  their beats. Each gesture is one undo step, written once on mouse up; an open Conductor pass closes
  first.
- Pure arithmetic in `Source/TempoMap.h` over `conductor::Point`: insert, move, delete, toggle ramp,
  replace a range (freehand and line), and the automatic scale.
- Rules: the first point sits at beat 0 and cannot be moved in time or deleted; other points stay
  after beat 0; a point moved or drawn onto the beat of another replaces it; BPM is clamped to 20–300
  and rounded to 0.01. An inserted point takes the curve of the segment it splits. A freehand or line
  stroke replaces every point in its beat range; its points ramp to each other and the last one holds
  (step) until the next original point.
- The scale freezes during a gesture so the curve does not jump under the pointer.
- Height 40–240 px, default 64; collapsed shows a 20 px strip with the name, the BPM at the playhead
  and a curve preview. Both are document view state on the edit root, like the editor panel (F03):
  no undo step, no dirty flag, written on save, restored on open.

## Interface

- Header in the track column: "Tempo", the BPM at the playhead, the scale's top and bottom values and a
  collapse chevron. The bottom edge resizes the row.
- Lane: the tempo curve (steps and ramps), points, selection in the accent, bar grid and playhead as
  the rest of the timeline. No new colour.
- Select tool: click a point to select it (Shift adds), drag the selection (time on the grid, Alt
  bypasses; Shift fine BPM), drag on empty space for a marquee, click empty space to add a point.
  Draw and Paint tools: freehand; Shift-drag draws a straight line from the press point. Erase tool:
  removes every point the stroke crosses. Escape cancels a gesture.
- Double-click a point: inline BPM field; Enter commits, Escape cancels. Right-click a point: Ramp to
  next, Edit value…, Delete; on empty space: Insert tempo point here.

## Commands (category Tempo, no default keys, reassignable, not while a text field has focus)

- `Insert tempo point at playhead` — the BPM there, then selected.
- `Edit tempo point value…` — the inline field on the first selected point.
- `Tempo point: ramp to next` — toggles ramp/step on the selected points.
- `Collapse tempo track` — toggle.
- `Delete selection` deletes the selected tempo points while the tempo row has focus.

## Acceptance

- Clicking the lane adds a point at the snapped beat; one undo removes it.
- Dragging two selected points moves both in time and BPM with a live label; parts keep their beats.
- A freehand stroke over two bars writes one ramped point per grid step and replaces the points there.
- Shift-drag with the pencil writes a straight ramp.
- After a Conductor pass the lane shows its ramps and the restore point, live during the pass.
- Height and collapsed state survive save and reopen.

## Out of scope

- Meter changes in the row, curved (bezier) segments, copy/paste of tempo points, tempo in the piano
  roll, MIDI import/export changes, a tempo inspector.

## Validation

2026-10-29, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `rtk cmake --build build-tracktion-matched --parallel 6` succeeded;
  `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 5/5.
- `Tests/TempoTrackChecks.h`: insert/remove/ramp/move/replace-range/scale arithmetic; invalid maps refused;
  parts keep beats; one undo per write; height clamp, collapsed state and map survive save/reopen.
  Lane gestures on a standalone `TempoLane`: click adds a snapped point (one undo), two selected points
  move with a live label, freehand writes 33 ramped points over two bars at 1/16, Shift-drag writes a
  line, erase keeps the first point, ramp toggle, delete refuses the first point, double-click field
  commits on Enter, chevron collapses, ruler clicks fall through.
- `Tests/CommandChecks.h`: 110 actions; insert at playhead and collapse via the registry.
- Older timeline checks now offset their pixel coordinates by the tempo row (rows start under it).

Not claimed: GUI launch screenshot, native gestures, the lane updating live during a Conductor pass
(code path only), VoiceOver, Release and Windows.
