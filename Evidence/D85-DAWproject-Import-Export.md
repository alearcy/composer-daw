# D85 — evidence

## Interview (2026-12-02)

- E05 (DAWproject coverage probe) is merged into D85: coverage is measured as part of D85 acceptance.
- Targets, both directions: Cubase / Nuendo, Studio One, Bitwig, Reaper and others.
- Clef-only content on export: flatten what can be flattened into standard data, drop the rest, show a report.
- Import opens as a new untitled project with a report; no merge into the open project.
- Reconnaissance: Tracktion Engine (pinned 8032dfed) ships `project/dawproject` with parse/write and its own
  tests; Clef data (chords, articulations, …) lives in custom children of the Edit state, which that module
  ignores.
- Decision (2026-12-02): Clef implements its own reader and writer on the open specification (bitwig/dawproject,
  MIT) with JUCE XML and ZIP; Tracktion's module is not used.
