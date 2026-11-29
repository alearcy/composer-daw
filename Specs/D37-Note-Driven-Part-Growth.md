# D37 — Note-driven part growth

Status: implemented 2026-10-28; automatic checks and build recorded below. Native GUI acceptance
remains the composer's separate evidence.

## Scope and decisions (composer, 2026-10-28)

- Moving, resizing, inserting, duplicating or pasting notes past the part end grows the part instead
  of stopping at the boundary ("muro").
- The part grows **right** to the furthest resulting note end, and **left** when the resulting note
  starts before the current part start, provided the part start is greater than zero.
- A part that already starts at project beat 0 cannot grow left: notes cannot enter a negative
  timeline. The gesture clamps there.
- Growing the start keeps every note's absolute musical position. The part start moves earlier and
  all local note starts shift by the same amount; unselected notes do not move in the project.
- The part end follows the note or group exactly; Snap applies to the gesture that moved the note,
  not to an extra rounding of the part boundary.
- Shortening a part through the ruler/arrangement still refuses a trim that would cut a note. Notes
  never shrink the part automatically.
- Note edit and part growth are **one undo step**, including when both the start and the length move.
- A loop that covered the whole part before the edit follows the new boundary. A partial loop is
  left untouched.
- The whole gesture set grows the part: mouse move, both note edges, arrow keys, the numeric note
  inspector, Draw, Paint, paste and duplicate.
- While a mouse preview moves notes before the part start, the piano-roll display shifts the new
  boundary into view and keeps the preview at its final local coordinates.
- There is no new maximum length beyond the existing engine limit (`1,000,000` beats).

## Invariants

- One Tracktion model and one undo history: a committed note movement and its part growth are one
  step; an invalid edit leaves both the model and the history untouched.
- A part start never becomes negative. A part at 0 keeps its start; its notes clamp at 0.
- Growing never changes another note's absolute position, pitch, velocity or duration.
- The left/right growth is a boundary operation, not a time stretch: note durations are unchanged.
- Existing save/open validation still rejects documents whose notes exceed their part.

## Out of scope

- Negative project timeline, automatic part shortening, controller-lane point growth, audio clips,
  native GUI acceptance, VoiceOver, listening, Release and Windows.

## Evidence

[History and evidence](../Evidence/D37-Note-Driven-Part-Growth.md).
