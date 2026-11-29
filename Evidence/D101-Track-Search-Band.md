# D101 — Track band: add-track "+" and track search filter · evidence

[Specification](../Specs/D101-Track-Search-Band.md)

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
