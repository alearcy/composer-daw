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

## Report

The probe README gains an ARA section: revisions, commands, result per criterion, any Tracktion or JUCE
limitation found (threading, model-update ordering, missing content types, licence of the SDK), and a
recommendation for D87: use Tracktion's host as is, wrap it, or replace it.

## Evidence — 2026-11-14

- Automated: `ctest -R TracktionAra` passes (5.7 s) and `TracktionFeasibility` still passes; criteria 1–6
  met with ARA SDK 2.3.0 and Melodyne 5.4.2, no Tracktion or JUCE patch. Details, revisions, commands
  and limits: [probe README](../Research/TracktionProbe/README.md#ara-2-probe-e02--14-november-2026).
- GUI launch: `TracktionAraProbe --gui` starts, opens the audio device and shows the transport window and
  a plugin window. Their content was not inspected (no screen capture permission).
- Manual, by the user on 2026-11-14: criteria 7 and 8 pass — notes visible in Melodyne's editor, a pitch
  drag is audible on playback and the editor follows the transport.
- Recommendation for D87: use Tracktion's ARA host as is. D87 must enable
  both `TRACKTION_ENABLE_ARA` and `JUCE_PLUGINHOST_ARA`, turn clip proxies off for ARA clips
  (`setUsesProxy(false)`), and serve ARA instances from Composer's plugin window.

## Out of scope

Windows, AU ARA, other ARA plugins, alignment tools, any Composer UI, distribution licensing.
