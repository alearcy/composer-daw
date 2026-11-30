# D109 — Dual channel strip: evidence

Spec: [D109](../Specs/D109-Dual-Channel-Strip.md).

## 2026-11-30

- Request: a Logic-like double strip. Interview: sends also drive the right strip, one level of buses only,
  the master leaves the right side empty, always double.
- Feedback 1: the first, 420-pixel layout was rejected: both strips fit in the current width, and track
  details belong only to the selected track, as a common header. Revised mockup approved ("Approvo").
- Checks: `cmake --build build-tracktion-matched`; `ctest --test-dir build-tracktion-matched -LE "needs-"`
  59/59 passed (ProjectSession includes the new D109 checks and the D25 layout checks updated for the
  column). The four `needs-*` tests (ARA, playlist timing) were not run: the change does not touch them.
- Rendered from real components (`ProjectSessionTests --render-commands`) at 1040x740, 1440x900 and
  1440x1200 and compared with the mockup. At 900 pixels of window height M / S and output need scrolling.
- Not done: native GUI gestures, right-click menus in the running app, CI on a pull request. The
  `disable-strip`, `freeze-point-*` and `quarantine-slot` library snapshots still show the D25 layout.
- Feedback 2: the strip is too tall. Height options mocked up (same artifact, `Height.dc.html`); the user chose
  today's layout with a shorter fader, accepting empty space between the track details and the columns.
- Fader fixed at 156 (was at least 208, stretching). `ctest --test-dir build-tracktion-matched -LE "needs-"`
  59/59 passed; renders at 1440x1200 checked and the library snapshot regenerated.
- Feedback 3: 156 made the fader far too small, the columns taking about half of the drawer. The columns now
  take two thirds of it, with D25's 208 minimum fader.
- CI green on alearcy/composer-daw pull request 20. The composer accepted the behaviour in the app on 2026-11-30
  ("Sì, chiudi D109").
