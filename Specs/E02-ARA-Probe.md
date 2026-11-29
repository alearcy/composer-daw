# E02 — Probe: ARA 2 through Tracktion with Melodyne

Status: DONE — 2026-11-14. Automated criteria 1–6 pass; criteria 7–8 confirmed on screen by the user.

Builds on [E01](E01-Tracktion-Feasibility.md): same isolated `Research/TracktionProbe`, same verified
Tracktion 3.5.0 / JUCE 9.0.5 pairing. Gates D87 (ARA 2 support); it decides whether D87 can rely on
Tracktion's ARA host or needs its own.

## Scope

Prove that Tracktion's built-in ARA 2 host (`TRACKTION_ENABLE_ARA=1`, `plugins/ARA/`) drives the
installed Melodyne 5 VST3 on macOS. Nothing in the Composer app changes: no command, no UI, no
`.composer` schema change. Neither Tracktion nor JUCE sources are patched; a required patch is a finding,
not a fix.

## Setup

- ARA SDK: `github.com/Celemony/ARA_SDK`, latest stable release, cloned with submodules into the
  git-ignored `.dependencies/ARA_SDK`; revision recorded in the probe README.
- New CMake option `ARA_SDK_DIR`. When set, a second target `TracktionAraProbe` is built with
  `TRACKTION_ENABLE_ARA=1` and the SDK on the include path. `TracktionProbe` and the main build stay
  unchanged when it is unset.
- Melodyne is found at `/Library/Audio/Plug-Ins/VST3/Melodyne.vst3`. When it is missing the automated
  test reports skipped, never passed.

## Acceptance

Evidence is recorded per kind and kept separate.

Automated, headless (`ctest -R TracktionAra`):

1. Melodyne scans as a VST3 and Tracktion reports it as a valid ARA 2 factory.
2. A wave clip on a generated pitched test file switches to Melodyne mode and its ARA document,
   audio source and playback region are created without error.
3. Analysis completes within a timeout and the note content reader returns at least one note.
4. An offline render of the clip through Melodyne has the expected length and is not silent.
5. Save, destroy and reopen the Edit: the clip is still in Melodyne mode and the ARA archive restores
   (analysis is not redone from scratch, or the difference is recorded).
6. Tempo and position sync: changing the Edit tempo and moving the clip reaches Melodyne — the render
   after the change differs in the expected direction and no ARA assertion fires.

Manual, on screen (`TracktionAraProbe --gui`):

7. A minimal window shows Melodyne's ARA editor for the clip with detected notes visible.
8. Dragging a note's pitch in Melodyne is audible on playback through the default output, and
   transport position follows in the Melodyne editor.

## Out of scope

Windows, AU ARA, other ARA plugins, alignment tools, any Composer UI, distribution licensing.

## Evidence

[History and evidence](../Evidence/E02-ARA-Probe.md).
