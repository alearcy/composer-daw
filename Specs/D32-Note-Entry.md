# D32 — Piano-roll note entry and two-edge resizing

Status: implemented 2026-10-28; automatic checks and build recorded below. Native GUI gestures and
user acceptance remain the composer's separate evidence.

## Scope

- A new note starts with the **proposed length**, not with a fixed toolbar value. Draw keeps its own
  last inserted length; Paint always uses the explicit **Durata** seed. The first Draw proposal is
  the current **Durata** value until a Draw insertion exists.
- Changing **Snap** also seeds the proposed length with the selected grid value; changing **Durata**
  seeds it explicitly. A `Libero` grid does not change the proposal.
- A single Draw click inserts the Draw proposal. A Draw drag sets the length from the pointer and that
  committed length becomes the Draw proposal for the next note.
- Paint always uses the **Durata** seed for every repeated note and never overwrites the Draw proposal.
- Resizing an existing note does not change the proposal.
- The Draw proposal lives in the editor session: new/open document returns it to the Durata value and
  it is not saved in `.composer`.
- Draw and Paint show a dimmed **ghost** note under the pointer before insertion. It uses the snapped
  start, the pitch row, the proposed length and the same clip clamp the click will apply.
- The ghost is hidden over committed notes, during any gesture, for Select and Erase, and when the
  pointer leaves the note area. Hovering never mutates the model, selection or undo history.
- Notes resize from both ends. Grabbing the left edge moves the start and changes the duration while
  keeping the right edge fixed; grabbing the right edge keeps the start fixed. Both edges use the
  current snap, Alt bypasses it, and the 1/960 minimum duration and part bounds still apply.
- A selected group resizes together from either edge by the anchor note's delta.
- The primary note shows a visible handle at both ends; the pointer shows the horizontal resize cursor
  near either edge (except with Erase).

## Out of scope

- Saving the proposed length with the document, a per-part length memory, and a second length model.
- Ghost previews for Select/Erase, for marquee, or over existing notes.
- Native gesture, VoiceOver, listening, Release and Windows acceptance.

## Invariants

- One Tracktion model, one undo history, one command registry. Hover/ghost is display-only; a note is
  added or edited only when the pointer is released, as before.
- One insertion gesture is one undo step; one resize stroke is one undo step.
- The proposal never exceeds the remaining part; a clipped insertion becomes the new proposal.
- Snap still controls start/edge alignment. Durata still names the explicit new-note length.
- The kit owns the ghost rendering and the two handles; the piano roll only supplies the proposed
  `NoteValue`.

## Design decisions

- The ghost reuses the part's track colour at low opacity with a faint outline, so it reads as a
  proposal without becoming a second selection colour.
- The length readout is the explicit seed, not a mirror of every insertion: Snap and Durata update it,
  while a dragged length such as 3/8 leaves it on its last named value and the ghost/next insertion
  carry the exact length. New/open clears the insertion override and returns to that seed.
- The first proposal remains the existing Durata default (1/4); changing Snap is an explicit re-seed.

## Later decisions

Decisions taken during feedback. Where they differ from the text above, they win.

- Paint uses the Durata value; Draw restores its last drawn length (see D36).

## Evidence

[History and evidence](../Evidence/D32-Note-Entry.md).
