# P03 — Split the large source files

Status: awaiting approval. The file map is proposed and approved before any code moves.

## Goal

Smaller source files, so an agent reads only the part a task touches.

## Behaviour

- Graphify finds the boundaries (painting, mouse and gestures, commands, model sync, persistence). The existing
  `ProjectSession*.cpp` split is the model.
- One file per commit. Build and `ctest` green, locally and in CI, before and after each commit.
- `CMakeLists.txt` is updated in every target that compiles the file (app, session library and both test
  programs); `graphify update .` after each move.
- Target: no file above about 2,500 lines where the boundaries allow it; otherwise the reason is written down.
- `AGENTS.md` gains: a source file above about 2,500 lines is split along its existing boundaries, as a
  reorganisation-only task, before more code is added to it.

## Out of scope

Behaviour changes, renaming public APIs, improvements made while moving.

## Acceptance

Same tests green, same behaviour, a table of lines per file before and after.

## Metrics

| File | Lines before | After |
| --- | --- | --- |
| `Source/Arrangement.cpp` | 9,719 | |
| `Source/ProjectSession.cpp` | 8,557 | |
| `Source/RackEditor.cpp` | 5,259 | |
| `Source/MainComponent.cpp` | 4,939 | |
| `Source/PianoRoll.cpp` | 3,606 | |
| `Source/ProjectSession.h` | 2,758 | |

`Source/ProjectSessionRacks.cpp` (2,530) is at the limit and is reviewed with the map.
