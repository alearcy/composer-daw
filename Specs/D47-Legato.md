# D47 — Legato with tick overlap; overlap only between different pitches

## Status

Specified 2026-10-30 from the composer interview; implemented 2026-10-30; accepted by the composer 2026-10-30. Builds on [D46](D46-Multi-Part-Editor.md)
(several parts in one editor) and [D37](D37-Note-Driven-Part-Growth.md) (part growth).

## Requirement (composer interview, 2026-10-30)

1. **Scope.** Legato acts on the selected notes only; without a selection it is unavailable.
2. **Target.** Each selected note ends at the next later attack of its part, of any pitch, selected
   or not (revised 2026-11-09: every selected note with a following note is joined, not only those
   followed by another selected note). Notes sharing a start (a chord) move together to the same
   next attack.
3. **Exact length.** The new end is `next attack + overlap`, so notes already longer are shortened.
4. **Last attack.** Selected notes with no later attack in their part keep their length.
5. **Overlap.** A positive integer number of ticks (960 per quarter), 0–960. 0 means no overlap:
   the note ends exactly at the next attack.
6. **Same pitch never overlaps.** A note never ends past the next start of a note of the same pitch
   in its part (selected or not); the overlap is cut there.
7. **Several parts (D46).** Each part is computed on its own: notes of another part are never a
   target nor a limit. One undo step for the whole command; parts grow per D37.
8. **Control.** In the MIDI editor toolbar, next to the tools: a **Legato** button and, beside it, the label "Overlap (tick)" and
   a ticks field for the overlap, always applied by the button and the command.
9. **Persistence.** The overlap is an application setting: same for every project, kept across
   restarts.

## Revision 2026-11-13 (D102)

Legato moved from the MIDI editor toolbar into the MIDI functions drawer (D102): an Overlap slider and
Apply with a live preview. The rule, the setting and the command are unchanged; the toolbar button,
label and field below are retired.

## Command

**Legato** (Piano Roll), through the registry, the Actions list, Commands search and the Edit menu,
with an assignable keystroke (no default) and live bindings in the button tooltip (D17). Enabled
when the editor is open with at least one selected note.

## Edge cases

- Invalid field text (non-numeric, negative, above 960) is refused: the field returns to the saved
  value.
- A selection with a single attack changes nothing and adds no undo step.
- Same-pitch notes with the same start are not a limit for each other.

## Validation

2026-10-30, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `rtk cmake --build build-tracktion-matched --parallel 6` succeeded and
  `rtk ctest --test-dir build-tracktion-matched --output-on-failure` passed 5/5.
- `Tests/MultiPartChecks.h::legato` covers: the 0–960 range and persistence; disabled without a
  selection; a chord moving to the next attack + 120 ticks; a long note cut at an unselected
  same-pitch note; the overlap stopped at the next same-pitch note; last attack and unselected notes
  unchanged; a second part computed on its own; one undo step.
- `CommandChecks` (159 actions) and the Edit-menu check include Legato.

Not claimed: native GUI gestures on the toolbar button and field, listening, Release and Windows.
