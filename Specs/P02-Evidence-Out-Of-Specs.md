# P02 — Evidence out of the specs

Status: awaiting approval.

## Goal

A spec holds only the current truth, so an agent reads fewer words per task. History moves to `Evidence/`.

## Behaviour

- For each spec, the Implementation, Feedback, Evidence and similar sections (Validation, Status history, Closure,
  Follow-up, Revision) move to `Evidence/Dxx-<Name>.md`, word for word: dates, composer quotes, commands, results.
- A spec keeps Interview, Behaviour, Out of scope, UI, Acceptance, Resolved points and a link to its evidence.
- A decision taken later, during feedback, is first written into Behaviour or Resolved points.
- Headings that fit neither list are classified by content, and the mapping is reported.
- `AGENTS.md` and `TASKS.md` say new evidence goes in `Evidence/`, read only when the history is needed. It is not
  a planning document.

## Constraints

- No content lost. No code change. Relative links in moved text keep working.

## Acceptance

1. A script compares the words of each original spec with the new spec plus its evidence file: nothing missing;
   the only additions are the decisions written back, links and headings, listed per file.
2. No broken relative links.
3. A report gives the words in the specs before and after, in total and for the ten longest.

## Metrics

Before (2026-11-29): 117 specs, 187,144 words. Ten longest:

| Spec | Words before | After |
| --- | --- | --- |
| D59-FX-Composer | 10,703 | |
| D63-Articulation-Lanes | 10,312 | |
| D06-Chords | 6,534 | |
| D73-Audio-Quantise | 5,448 | |
| D66-MIDI-Takes | 4,447 | |
| D05-Audio-Editing | 4,267 | |
| D25-Track-Inspector | 4,261 | |
| UI10-Component-Library | 4,191 | |
| D28-MIDI-Controller-Lanes | 3,774 | |
| D38-Latency-Compensation | 3,454 | |
