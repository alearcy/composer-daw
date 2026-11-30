# P03 — Split the large source files

Status: approved. One pull request per original file, one commit per new file; build and `ctest` green locally per commit, CI per pull request.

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

## Proposed file map

Line counts are estimates from the current boundaries. Order of work is top to bottom, one original file per
pull request, one new file per commit. Headers marked private are included only by the files of their own group.

| Original | New files (new code from the original) | Left in the original |
| --- | --- | --- |
| `ProjectSession.h` | `ProjectSessionTypes.h`: the public nested types, in a base `ProjectSessionTypes`, so every `ProjectSession::X` name stays valid | ~2,200 |
| `ProjectSessionRacks.cpp` | `ProjectSessionMacros.cpp`: macros, modulation, snapshots, templates (~1,400) | ~1,100 |
| `ProjectSession.cpp` | `ProjectSessionDevices.cpp` (inputs, outputs, monitoring, step listeners), `ProjectSessionTransport.cpp` (record, play, tempo, position), `ProjectSessionMixer.cpp` (channels, effects, sends, sidechain, routing), `ProjectSessionEditing.cpp` (parts, notes, controllers, undo), `ProjectSessionDocument.cpp` (save, open, MIDI files, track presets), `ProjectSessionFolders.cpp`, `ProjectSessionMarkers.cpp` (markers, locators) | ~1,500 |
| `MainComponent.cpp` | `MainComponentSettings.cpp`, `MainComponentMenus.cpp` (routing, instrument, effect menus), `MainComponentRender.cpp` (ARA, glue, render, freeze, bounce), `MainComponentDocument.cpp` (open, startup, save) | ~2,400 |
| `PianoRoll.cpp` | `PianoRollViews.h` (private): canvas, keyboard, ruler, lanes and part column, moved whole (~1,800) | ~1,800 |
| `RackEditor.cpp` | `RackEditorDisplays.h` (private, ~900), `RackEditorViews.h` (private: node view and graph), `RackEditorNodeView.cpp` (~1,900) | ~1,800 |
| `Arrangement.cpp` | `ArrangementTimeline.h` (private: the `Timeline` declaration), `ArrangementTimeline{Headers,Lanes,Mouse,Paint,Inline,Audio}.cpp` (~1,000-2,000 each), `ArrangementMenus.cpp` | ~1,400 |

Helpers in anonymous namespaces that two new files need move to a private header of the group.

`Arrangement::Timeline` is a single class body of about 7,300 lines, so it is the one case that is not a pure
move: its large member functions become out-of-line definitions (declaration in the header, same signature and
body in a `.cpp`).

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
