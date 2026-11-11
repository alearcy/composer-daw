# D34 — MIDI part resizing from the editor and the arrangement

Status: implemented 2026-10-28; automatic checks and build recorded below. Native GUI acceptance
remains the composer's separate evidence.

## Scope and decisions (composer, 2026-10-28)

- A MIDI part resizes from its **right/end edge**; the start stays fixed. Both lengthening and
  shortening are allowed.
- Notes keep their absolute musical positions. The operation changes the part boundary only; it never
  time-stretches or moves MIDI content.
- Shortening is refused if any note would end beyond the new boundary. The model is untouched and the
  status bar explains why. Notes ending exactly at the boundary are allowed.
- The editor snaps the part end to its current Snap (Alt bypasses). The arranger snaps the end to whole
  project beats (Alt bypasses).
- The editor exposes the part end as a ruler handle plus a vertical boundary line through the grid.
  The arrangement exposes the same gesture through the part's right-edge cursor band.
- MIDI parts only. The project's part model already contains MIDI clips; audio clips are not parts.

## Implementation

- `ProjectSession::resizePart(identity, length)` validates the range, returns unchanged for a
  no-op, rejects a trim that would cut a note, starts one `Ridimensiona parte MIDI` transaction, and
  keeps the clip offset, track, name, notes, selection and active track. A loop that covered the
  whole selected part follows the resized end; a partial loop is left untouched.
- `PianoRoll` owns a part-end preview in part-local beats. Its ruler draws a grip and a boundary line,
  the grid draws the same boundary, and a live drag expands the canvas when the part grows. Release
  commits; Escape cancels. The preview uses Snap/Alt and the same 1,000,000-beat project limit.
- `Arrangement::Timeline` treats the six-pixel band at a part's right edge as a horizontal resize
  target. Dragging previews the new part length, whole-beat snapping unless Alt is held, and expands
  the timeline while growing. Release commits; a blocked trim restores the preview and reports the
  error. Escape cancels.
- `UI/DESIGN.md` records the arrangement edge band and the editor ruler grip/boundary.

## Invariants

- One Tracktion model and one undo history: one completed resize is one undo step; a failed trim
  leaves no history entry.
- A shortening never deletes, truncates or hides a committed note; the composer must move or delete the
  tail first.
- Resizing never changes the part start, track, name, note timing/pitch/velocity, selected part or
  active track. It marks the document modified only on a real change.

## Out of scope

- Time-stretching MIDI content, resizing from the left edge, audio-clip resizing, and a numeric part
  length dialog or keyboard command.
- Controller-lane points are not part of the trim guard: they remain in the sequence if they lie
  beyond a shortened end. Only notes block a trim.
- Native gesture, VoiceOver, listening, Release and Windows acceptance.

## Validation

2026-10-28, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

Automatic evidence:

- `rtk cmake --build build-tracktion-matched --parallel 6` succeeded and
  `rtk ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4.
- `rtk cmake --build build-style-kit --parallel 6` succeeded and
  `rtk ctest --test-dir build-style-kit --output-on-failure` passed 1/1.
- `Tests/ProjectSessionTests.cpp` covers lengthening, note invariance, one-step undo/redo, a note
  ending exactly at the new boundary, a blocked trim that leaves the model and history untouched,
  invalid lengths, loop-follow, and save/reopen.
- `Tests/ChromeAndToolsChecks.h::checkPartResize` covers the arrangement resize cursor, lengthening,
  fixed start/notes, one-step undo, whole-beat snapping, Alt bypass, and a blocked trim with status.
  `checkPianoRollPartResize` covers the editor ruler cursor, a rendered grip pixel, snap, Alt bypass,
  note invariance, one-step undo and a blocked trim with status. The grid boundary line was not
  separately sampled; the composer's native GUI check remains separate.

Not claimed: native gestures, VoiceOver, listening, Release and Windows.
