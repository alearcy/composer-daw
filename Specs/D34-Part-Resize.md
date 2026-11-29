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

## Evidence

[History and evidence](../Evidence/D34-Part-Resize.md).
