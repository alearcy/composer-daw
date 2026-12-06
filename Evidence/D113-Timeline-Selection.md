# D113 — Timeline selection: history and evidence

- 2026-12-05: from the D112 trial. Interview: drag on the ruler (click still locates); Paste inserts time;
  independent of loop and punch; locators move with the time.
- The first D112 implementation moved the whole project (commit 7d82dd1: time maps for tempo, meter, chords,
  markers, blocks and locators, with tests). Reuse them from there.
- 2026-12-05: spec approved ("Approvo, fai il mockup").
- 2026-12-05: mockup made with Claude Design: https://claude.ai/artifact/MymSN641W82wXUy4i6uFmV. Not rendered or
  checked visually by the author. Drawing a paste inside a block raised the straddling case, proposed in the spec.
- 2026-12-05, mockup feedback: show a fitting pointer, and check the interference with positioning the playhead
  by hand. Dragging the ruler scrubs today (D04, requested by the composer); a grip on the playhead is proposed.
- 2026-12-05: mockup approved ("Approvo"), with the playhead grip and the splitting of straddling items.
- 2026-12-06: implemented. `ProjectSessionTimeline.cpp` holds the selection and the edits; the whole-project time maps
  of commit 7d82dd1 came back (`RangeSelection.h`), with straddling blocks, chords and range markers split around an
  insert and the copy's tempo and meter written in the same pass as the shift, because the tempo map must be final
  before anything is placed. Parts reuse the D112 capture and placement (`captureRange`, `placeRange`).
  Checks: `ProjectSessionTests --timeline` (session, every item kind, one Undo each) and `--timeline-ui` (ruler click,
  drag, grip, Escape, keys; snapshot `UI/Library/snapshots/timeline-selection.png`). Two older checks changed with the behaviour: the ruler cursor in
  `ChromeAndToolsChecks` now expects the Range glyph away from the playhead, and the D04 scrub check in
  `ProjectSessionTests` drags from the playhead's grip.
- Not covered by the automatic checks: recording and frozen-track refusals (shared with D112's `rangeRefusal`), a paste
  from another project (refused by comparing the copy's project), listening across both joins (composer).

