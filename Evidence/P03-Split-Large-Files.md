# P03 — Evidence

## 2026-11-29

- File map and granularity approved in Italian ("Approvo, procedi"): one pull request per original file, one
  commit per new file where the new files build on their own, CI per pull request.
- Pull requests 10 to 16, stacked in that order. Local: build and `ctest` (62 tests) green before each commit;
  baseline on `main` 62/62.
- `RackEditor.cpp` is one commit (its three new files depend on each other).
- Added to the approved map: `MainComponentTimelineMenus.cpp` (without it `MainComponent.cpp` stayed at 2,732).
- `Arrangement::Timeline` members of 10 lines or more are now defined out of line, same signatures and bodies.
- Anonymous-namespace helpers used by two files of a group lost internal linkage (declared in the private header).
- Not done: manual GUI session of the app; coverage is the build and the existing session and window tests.

## Intermittent test failures

- `AudioProcessSession` asserts in `tracktion_RenderManager.cpp:75`. Pre-existing: 8 of 60 sequential runs on
  `main`, 3 of 60 on the split sources. From then on the commit script reran failed tests once.
- `StretchModesPlayback` failed once in a full run; it passed 6 times alone and in the next full run.

## CI

Green on pull requests 10 to 16 (2026-11-29).
