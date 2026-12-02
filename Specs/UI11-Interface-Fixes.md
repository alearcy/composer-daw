# UI11 — Interface fixes

Status: all nine items implemented; manual checks confirmed by the composer (2026-12-02); CI on the pull request open. History: [Evidence/UI11-Interface-Fixes.md](../Evidence/UI11-Interface-Fixes.md).

Mockup: [Clef UI11](https://claude.ai/artifact/B4RmwurzW2sChNyH87d6Yt); items 1 and 5 approved, item 3 as variant A
with C when narrow.

## Behaviour

1. **Dialogs.** No stock JUCE dialog: every question, text prompt and warning is the kit's [dialog](../UI/Library/components/dialog.md):
   a 480-px box over the dimmed window, Return runs the primary button, Escape or a click outside cancels. The
   save question reads "Save changes to “name”?" with Cancel, Don't save and Save. Native macOS file choosers
   stay, and so does the stock alert for a failed launch, which has no window to host a box.
2. **Status row.** ASSISTANT | BROWSER use the same targets, gap and divider tick as EDITOR | MIXER.
3. **Sample rate and bit depth** of the open audio device show after the time counter in the same
   seven-segment well. Wide (112 px): "48 kHz 24 bit"; narrow (72 px): "48 | 24"; with no room, hidden, before
   the time counter yields. kHz drop trailing zeros; no device reads "--". A 32-bit device reads "32": the
   device API does not say whether it is float. Not red while recording. A click runs Audio settings. At the
   minimum width the format word narrows so the bars counter clears the search glyph.
4. **Assistant close** is the same tool button as the editor's and mixer's.
5. **Hidden notes.** The piano roll marks notes scrolled out of view with 3-px ticks on the grid edges, in the
   track colour: top and bottom at the note's x and length, left and right at its pitch row; display only; notes
   Fold hides get none ([piano roll](../UI/Library/views/piano-roll.md)).
6. **Narrow text** is never squeezed: it ends in "…" and the full text is a tooltip.
7. **Position counters** update at the display's frame rate.
8. **Part names** stay at the view's left edge while their part scrolls under it.
9. **Button captions** centre on the button body, without its shadow.

## Acceptance

- Manual: counters during playback, sticky names while scrolling horizontally, a truncated label's tooltip.
- Snapshots match the approved mockups for 1, 3 and 5; CI green on the pull request.
