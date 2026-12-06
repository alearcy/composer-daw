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
- Approval (2026-12-02): "Approvo. Non fare mockup. Non è necessario. Lascio a te decidere dove mettere le voci
  di menu e i comandi." The report reuses `style::Dialog`; both commands sit in the File menu after Export MIDI,
  with no default keys.

## Implementation notes (2026-12-02)

- The upstream repository (pinned at ee4dcdde) ships the schemas and one WAV in `test-data/`, but no example
  `.dawproject`; its Java tests generate them. The automated import check uses a hand-written archive shaped like
  those tests (MIDI CC inside clips, audio in seconds with offset and fades, a master channel with a device,
  scenes).
- Plugin state: export writes a VST3 plugin's own `.vstpreset` (JUCE `VST3Client::getPreset`) and an AU's
  state as JUCE stores it; import converts a `.vstpreset` back into JUCE's VST3 state and matches the class ID
  through JUCE's `deprecatedUid` hash, else name and vendor. A plugin not installed stays as a missing plugin.
- Keyswitches written for articulations: 1/64 beat before the span, 1/16 beat long, the row's Sends velocity.

## Closure (2026-12-04)

- The composer: "D85 puoi chiuderlo con prove fatte da me" (D85 can be closed on tests done by me).
- The DAWs, directions and individual results of those tests, and the GUI check of menus and report dialog,
  were not reported to the agent; no target DAW is recorded as verified individually.
- CI: green on the D85 pull request (run 46973117472) and on main afterwards (run 47158666578).
