# D86 — Score lane: history and evidence

## 2026-12-09 — Composer interview

Prompted by a reference screenshot of another DAW showing a read-only staff under the piano roll.
Answers (Italian, summarised):
- Placement: a lane in the lane stack, synced with the piano roll.
- Quantisation: display only; later also asked for a command that applies the written timing to the MIDI.
- Content: one staff per track with a part open in the editor.
- Interaction: click selects the note, click in a bar moves the playhead.
- Controls: Clean ↔ Faithful slider plus advanced settings, saved per track.
- Clef: automatic with per-track override; grand staff with automatic hand split.
- First version shows rhythm, key-aware spelling, D63 articulations, multiple voices and dynamics.
- Dynamics: only from a notation-only lane, never inferred.
- Transposing instruments: concert pitch with a toggle to the transposed part.
- Style: dark, inside the kit. Playback: highlight sounding notes, follow the piano roll, show the playhead.
- Spacing: aligned with time. Several tracks: one staff per track.
- Acceptance: a freely played piano sketch reads cleanly at the default setting.
- Commands: show/hide, concert/transposed, cleaner/more faithful, apply written timing to MIDI.

## 2026-12-09 — Approval

The composer approved the spec and the mockup (https://claude.ai/artifact/EYLyY5XGusMrDGNun4KReb) as drafted: "Approvo". Implementation deferred.

## 2026-12-09 — Implementation start (branch d86-score-lane)

Composer's answers to two points the mockup and spec left open: dynamics are written with the current editor tools
("Strumenti attuali"); the per-track settings offer a fixed hand split too ("Anche split fisso").

Implemented: the lane (dynamics strip, toolbar, staves), nine registry commands, per-track settings, notation
dynamics, apply written timing, `UI/Library/views/score-lane.md`. Automated (Debug, `build-tracktion-matched`):
full `ctest` 74 tests, one expected failure (command count, updated; `ProjectSession` and `ScoreLane` then pass),
`LoadTemplate` skipped; `ctest -R ScoreProbe` (`build-score`) passes. Real-component snapshots compared with the
mockup. Open: composer acceptance in the app (criterion 1 and gestures), listening not applicable, CI, commit.

## 2026-12-11 — Dynamics lane on its own

Composer: "la lane dynamics non deve comparire solo quando c'è score ma anche normalmente tra le altre lane che si
possono aggiungere"; chosen option "Solo lane autonoma" (no strip inside the score). Automated (Debug,
`build-tracktion-matched`): `ctest -R "^(ProjectSession|ScoreLane)$"` passes; snapshots `score-lane.png` and
`score-dynamics.png` regenerated with `ProjectSessionTests --score-lane <dir>`. Not checked by hand in the app.
