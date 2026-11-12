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

## Evidence

Implementation 2026-11-12:
- Kit: `SearchField` (raised field, glass, clear button, Escape), `paintMatchHighlight`, `Icon::hidden`,
  `trackBandHeight` = 36 (replaces `globalSeam` and the interim 4-px `globalGap`). Matching in
  `Source/TrackFilter.h`, shared by both surfaces.
- Arrangement: the band (search, then "+") in `Timeline`; `rebuildRows` filters; folder disclosure reads
  open while filtering; hidden-match mark and match wash in the header paint; count and no-match text.
- Mixer: a 30-px search row; `ProjectSession::mixerLayout(filter)` filters the bank, never the dock.
- Commands: `findTrack` (Cmd+F) and `showAddTrackMenu` (no default key), 406 actions. "The mixer has
  focus" is read as: the mixer search is focused or the pointer is over the shown mixer (the mixer never
  takes keyboard focus). New, closed, reopened and imported documents clear both searches; choosing an
  item from the "+" clears the arrangement search and focuses the timeline so the command runs.
- Programmatic text applies synchronously (`setSearchText`): JUCE's change message is asynchronous.

Automated (2026-11-12): `cmake --build build-tracktion-matched` OK; `ctest` 13/13 passed.
`TrackSearchChecks` covers substring/case/trim matching, enclosing folder shown while its saved collapse
stays, D54-hidden match shown with visibility unchanged, bottom block and mixer dock kept, no undo
step, exact restore on clear, mixer and arrangement filters independent. Existing checks that hard-coded
the first row's y now add `trackBandHeight`; D93's "no button in the timeline" check now expects the
band's single "+"; two fixtures grew by the band height.

GUI (2026-11-12, background control, Arrangement playlist session): band at rest matches board 1 (no
seam, field then "+", selected row clear of the band); typing "tracc" kept 3 of 4 tracks with the match
wash, count and ✕ (board 2); ✕ restored all rows; the mixer search "pia" kept Piano only, dock (Master)
kept, arrangement unfiltered (board 4).

Fix round 2026-11-12 (user: mixer click focused its search; fields misaligned; graphics; ✕ must be a
glyph): the mixer now accepts focus, so a click focuses the mixer and Cmd+F picks the mixer's search when
the mixer has focus (the pointer rule is gone); Escape in the mixer field returns focus to the mixer.
The arrangement field starts at the names' 6-pixel inset and the "+" is a flat `plus` glyph in the global
lanes' "+" column; the mixer field starts at the first strip's edge, under Sections. The clear control is
a painted `close` glyph (no child button). Checks: mixer wants focus; a press on the glyph clears; ctest
13/13. GUI: alignment and glyph seen. Field styling: variants on mockup board 5; the user kept the current raised field ("va bene come è adesso").

Fix round 2 (2026-11-12, user screenshot): the arrangement field's edge is now the header column's edge
(the rows' and the selection outline's), so its glass sits on the names' inset; the "+" glyph is in a
new `create` token (#E0913A, kit and tokens.json; `ToolButton::setRestColour`) so it never reads as a
global lane's "+". ctest 13/13; seen in the app.

Fix round 3 (2026-11-12): the field's live binding is drawn right-aligned in 10-px `disabled` while it
is empty (`SearchField::setShortcutHint`), the hint reads "Find track" / "Find channel" as in the mockup.
The arrangement lane's caption, glyph and chips were 1–2 px above its centre line (the kit centres a
caption on the first 20 px of a 24-px lane; raised bodies drop 2 px at the bottom); they now share the
lane's centre. ctest 13/13; seen in the app.

Fix round 4 (2026-11-12): a 1-pixel `divider` line at the band's top closes the global band, the light
replacement the user asked for after the 2-px seam was removed (a line, not a shadow: the library never
uses shadows as separators).

Fix round 5 (2026-11-12): the track column's vertical divider skips the track band, so the band reads as
one open strip after the "+".

Fix round 6 (2026-11-12): the band is 36 px so the field's 20-px body has 8 px above and 8 px below
(the top and bottom margins mirror each other); the "+" centres on the body.

User GUI check (2026-11-12): "Funziona tutto" — the "+" popup, Cmd+F and Esc. Not seen on screen: the hidden-track mark and a folder under a filter on screen
(covered only by the automated row checks). The plugin list's older search field was not migrated to
`SearchField`.
