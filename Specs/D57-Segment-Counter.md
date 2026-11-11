# D57 — Seven-segment position counter

## Scope

The transport's two position slots (the editable primary field and the secondary readout) show the
position as white seven-segment LCD digits in a dark recessed well, like a hardware counter.

In scope:

- Kit: `style::segmentsFor(char)` (the lit-segment mask of a character) and
  `style::paintSegmentDisplay(g, area, text, colour)`, which paints the well, faint unlit "8" ghosts
  under every digit, and the lit segments. Digits, `.`, `:` and `;` are drawn; other characters
  leave a digit-wide gap. Text is right-aligned and shrinks horizontally only when it would not fit.
- Host: both slots paint the display over their controls. The primary slot shows the plain text
  editor (caret, native editing) while it has keyboard focus, and the segments again on Return or
  Escape.
- Digits are soft white (`colours::text`) and turn the readable danger red (`colours::danger`) on
  both slots only while the transport is actually recording, back to white on stop. Record armed but
  not rolling stays white.
- Slots keep the transport row height and widen to 112 pixels so the longest format (samples,
  timecode) fits at full digit size.

Out of scope: new commands (no new user action), format choice, larger digits, editing in segments.

## Invariants

- Interaction is unchanged: typing a position and Return locates, Escape restores, clicking the
  secondary slot opens its format menu, the format button stays.
- Accessibility titles and the secondary tooltip are unchanged; painting creates no hit targets.
- The kit owns the picture (well, ghost alpha, segment geometry); the host passes text and colour.

## Acceptance

- Automatic: segment masks for `0`–`9`, `.`, `:`, `;` and an unknown character.
- GUI: both slots show segments in every format; primary editing shows plain text; digits are red
  only while recording.
