# P02 — Evidence out of the specs · evidence

[Specification](../Specs/P02-Evidence-Out-Of-Specs.md)

## Heading mapping (2026-11-29)

A section moves with all its subsections. Everything else stays in the spec.

**Moved**, by heading: Implementation (and "D0x — implementation"), Evidence, Validation, Verification, Follow-up,
Revision, Feedback, Closure, User acceptance, Diagnosis, Regression, Investigation, Report, Progress, Findings,
Changes from a GUI pass, Risks, Remaining, Correction, Clarification, Delivery, Security follow-up, Adapter
evaluation.

**Kept**, although the heading matches: Interview, Open questions resolved, Implementation constraints, Validation
required, Verification plan, Resolved points, Differences from the spec or mockup, Manual acceptance procedures,
Acceptance and proof, Required proof, Fixes (UI10), Approved and Proposed follow-ups (they are behaviour
contracts), Rack templates and presets dropped (D94), Compound Sends addendum.

**Classified by content, one by one:**

| Section | Goes to | Why |
| --- | --- | --- |
| D06 Status | Evidence | holds two later revisions, written back |
| D15 User acceptance | spec | a manual procedure linked from `TEST_GUI.md` |
| D63 Approved follow-up: spacing and note-attack snap | Evidence | mostly proof; rules written back |
| D63 Superseding user clarification, Immediate live selection correction | Evidence | rules written back |
| D66 Fix: New take did not create a take | Evidence | a bug report; the rule is written back |
| Other Status sections | spec | short headers with approval, design link and predecessors |
| Headings matching neither list (Scope, Goal, Requirement, Model, Design, dated feature sections, …) | spec | current behaviour |

Some dated feature sections kept in specs (for example D04, D11, D12, D15) still mix short verification notes with
behaviour; they were not split inside a section.

## Check (2026-11-29, local)

A throwaway script rebuilt both folders from `git HEAD` and compared word multisets per spec (link targets
ignored): nothing missing; the only additions are the "Later decisions" blocks, the two cross-links and the
headings, 108 files. All relative Markdown links and anchors in tracked files resolve; 50 were retargeted,
including two in `TEST_GUI.md` that were already broken.

Decisions were written back from every feedback, revision and follow-up section, and from the paragraphs of other
moved sections that name the composer or the user; the remaining implementation and validation text was not read
in full.

## Closure (2026-11-29)

CI green on pull request 9 (run 46305324848, job `macos`, 24 min 22 s). Closed by the composer ("Sì, chiudi P02").
