# F06 — Transport test stability under parallel ctest · evidence

[Specification](../Specs/F06-Transport-Test-Stability.md)

## Evidence

- Before: `ctest -j2` repeated (5 + 10 + 20 runs) failed Transport twice with
  "Hosted transport advances"; every Transport run logged `tracktion_Edit.cpp:739`.
- After: `ctest -j2 --repeat until-fail:25 --output-on-failure` — Transport 25/25 passed
  (25.95–28.98 s), PlaybackStartup passed, zero `tracktion_Edit.cpp:739` lines.
- Same run: `ProjectSession` failed once in 0.24 s with "A hidden window offers no anchor"
  (`Tests/MenuAnchorChecks.h`, F04). That check compares against a pointer position captured at
  its start, so a real mouse move during the run fails it. Unrelated to F06; fixed and recorded in F04.
