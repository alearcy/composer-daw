# D101 — Track band: add-track "+" and track search filter

## Status

SPEC AND MOCKUP APPROVED 2026-11-12 ("Approvo, fai il mockup"; "ok approvo", after the comment moving the "+" after the search field). CLOSED 2026-11-12 — user acceptance after the fix rounds: "Funziona tutto" (covers the "+" menu, Cmd+F and Esc checked by hand). Requested 2026-11-12 after the 4-pixel
`globalGap` fix: drop the thick seam under the global band and widen the gap enough to hold a "+" and a search
field. Interview 2026-11-12 (answers below). Extends [D93](D93-Track-Creation.md) (reverses its "no `+`"),
[D54](D54-Track-Visibility-Presets.md) (visibility), [D50](D50-Pin-Tracks-Top.md) (sticky blocks),
[D56](D56-Mixer-Bank.md) (mixer bank) and [D17](D17-Commands-And-Keybindings.md) (commands).

## Problem

The first track row sits right under a 2-pixel seam, so a selected row reads as glued to the global band. There
is no visible way to add a track from the arrangement (D93 removed the `+`), and in a large orchestral template
finding one track by name means scrolling.

## Scope

- **Track band.** The 2-pixel `globalSeam` closing the global band is removed. In its place a sticky **track
  band** sits between the global band and the first track row (pinned block included). It replaces the 4-pixel
  `globalGap`; its exact height comes from the mockup. Track rows never scroll under it.
- **"+" button** at the right of the search field, in the track-header column (revised 2026-11-12, mockup
  comment: "prima il find, poi add"). A click opens a popup with the D93
  creation commands in the same order as the native `Tracks` menu (`New Audio/MIDI Track`, `New FX Track`,
  `New Bus Track`, `Add Multiple Tracks…`), showing live bindings. Once D100 lands, the menu shows its MIDI/Audio
  items automatically because it lists the same commands. Opening the popup is a registry command
  (`Show Add Track Menu`, no default key).
- **Search field** first in the band, the "+" after it. Typing filters the arrangement rows live:
  - match: the trimmed text appears in the track name, case-insensitive (`vio` → "Violins 1", "Viola");
  - a track that matches is shown with its automation/take lanes as they were, and so is every folder that
    contains it, expanded while the filter is active, without changing its saved collapse state;
  - buses, FX returns and master (the bottom block) always stay visible;
  - a track hidden by D54 visibility that matches **is shown**, with a "hidden" mark (eye-off glyph,
    dimmed name) so it reads as hidden; it disappears again when the filter is cleared. Its visibility is not
    changed;
  - the filter is view state only: no undo step, not saved in the `.composer` file, cleared when the document
    changes. Selection, record arm, monitoring and the open editor are untouched; a selected track that does
    not match is simply not shown;
  - no match: the track area shows "No tracks match "<text>"".
- **Mixer search.** The mixer gets its own independent search field with the same matching, folder and
  hidden-track rules, filtering its musical bank; its FX/bus dock and master stay visible. The two filters never
  affect each other.
- **Keyboard.** `Find Track` (Cmd+F, assignable, in Actions and Commands search) focuses the search field of the
  surface that has focus: the mixer's when the mixer has focus, otherwise the arrangement's. In the field, Esc
  clears the text and returns focus to the surface it came from; native text editing keys work as usual.
- **UI library.** New component file for the track band (and the shared search field if it does not exist yet,
  reused by the mixer); `views/arrangement.md` and `views/mixer.md` updated; `globalSeam`/`globalGap` removed from
  the kit if nothing else uses them.

## Out of scope

Searching parts, markers or plugin names; regex or fuzzy matching; saving a filter as a visibility preset.

## Acceptance

1. No thick seam under the global band; the first track row (selected or not) has clear space above it.
2. "+" opens the creation menu; each item creates the same track as the `Tracks` menu item.
3. Typing filters rows as specified (substring, case-insensitive, parent folders shown and expanded, bottom
   block kept, D54-hidden matches shown with the mark); clearing restores the previous view exactly.
4. Filter changes create no undo step and are not saved; selection, arm and monitoring are unchanged.
5. Mixer search filters only the mixer, with the same rules.
6. Cmd+F focuses the right field; Esc clears and returns focus; the binding is reassignable and shown live.
7. Real-component snapshot matches the approved mockup.

## Design

Mockup (Claude Design, approved 2026-11-12): https://claude.ai/artifact/CbWF2PXKiXCPw3KUzAWTeN — boards 1 (band at
rest, first track selected), 2 (filter "vio": parent folder, hidden-track mark, match highlight, count, clear
button, no-match text), 3 ("+" menu), 4 (mixer search). Mockup proposals beyond the interview, approved with it:
the matched substring is highlighted in `accent`; the band shows "N of M tracks · Esc clears" while filtering;
a ✕ button clears the field; creating a track from the "+" clears an active filter so the new track shows.

## Later decisions

Decisions taken during feedback. Where they differ from the text above, they win.

- A 1-px `divider` line closes the global band. The field keeps the raised style; the "+" uses the `create` colour.

## Evidence

[History and evidence](../Evidence/D101-Track-Search-Band.md).
