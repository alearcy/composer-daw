# D111 — Project tabs

Status: spec and [mockup](https://claude.ai/artifact/42h2x9p3n97szLSPj5vjLZ) (boards "Window · project tabs above
the transport" and "Tab states and flows") approved 2026-12-03. Done and accepted. History and results: [Evidence](../Evidence/D111-Project-Tabs.md).
Builds on [D97](D97-Startup-Session.md) and [D98](D98-Startup-Chooser.md) (startup), [D108](D108-Session-Recovery.md)
(recovery per document), [D110](D110-Project-Templates-And-Track-Presets.md) (untitled documents),
[D85](D85-DAWproject-Import-Export.md) (import) and [D17](D17-Commands-And-Keybindings.md) (commands).
Prerequisite of E04 and D84 (plugins and rack shared across projects).

## Goal

Several projects (cues, themes, imported sketches) are open in one window and the composer switches between them
with a tab bar above the transport bar. Opening, creating or importing a project never replaces one that is open.

## Behaviour

### Tabs
- A tab row sits between the title bar and the transport bar, one tab per open project, in opening order. The front tab shows the project's name (untitled: "Untitled", imported: "Untitled · from
  <file name>"); a dot marks unsaved changes and becomes a close glyph on hover.
- The window title is the front project's name. The row is always shown, even with one tab.
- When the tabs do not fit, they shrink to 120 pixels, then a ▾ at the right of the row lists every tab.
- `+` at the end of the row (New project tab) opens a tab with the startup chooser on Recent. ⌘N keeps opening the
  D110 template panel. A tab showing a chooser closes with its ✕ or ⌘W; Escape also closes a tab opened for New….

### What opens a tab
- Open…, Open Recent, the startup chooser, New session, a template and Import DAWproject open the project in a new
  tab and bring it to the front. Import no longer asks to discard the open project's changes (D85 changes).
- A file that is already open brings its tab to the front instead of opening a second copy.
- A front tab holding an empty, untouched untitled session is replaced instead of kept; a template never is.
- The assistant's "new project" opens a new tab and does not warn about replacing.
- A recovery copy (D108) opens in its own tab; the remaining ones are then offered in a new tab.

### One project plays at a time
- Transport, audio device, MIDI and audio inputs, the metronome, monitoring, TAP and external controllers act on
  the front project only. One MCP server serves the front tab; Monitor FX belongs to the application.
- Switching away from a tab stops its transport (as Stop does) and releases its playback graph; its playhead,
  selection, view, lower panel, editors and undo history are kept and return with the tab.
- Background projects keep their plugins loaded (instant switch; memory grows with each project). They use no
  playback CPU.
- While recording, switching tabs, closing the recording tab and opening into a new tab are unavailable.
- Opening a project into a new tab uses the D97 loading screen inside that tab; the other tabs stay usable after
  it.

### Copy and paste across projects
- The clipboards become application-wide: parts (MIDI and audio, with their ARA state), controller points, automation
  points, chord events, transposition events and articulation directions copied in one project paste into another with the
  existing paste rules. Automation pasted into another project finds its tracks by name. There is no note copy and
  paste.
- Pasting an audio part copies its media into the target project's `Audio/` (or the untitled document's media
  folder) and rewrites its reference, as audio import does; the source project is unchanged. The copy runs on the message
  thread.
- Times paste in beats, so a pasted part follows the target project's tempo map.
- A pasted part keeps its track's target; plugins are never copied by part paste.

### Closing and quitting
- Close (⌘W) closes the front tab and asks to save only that project; closing the last tab shows the startup
  chooser.
- Quit with unsaved projects asks once: "N projects have unsaved changes" with Save all, Review each… (the existing
  per-project dialog, tab by tab) and Cancel. A cancelled save stops the quit.
- Each project keeps its own recovery copy (D108); a crash recovers every open project.

### Startup (D97, D98)
- The open tabs, their order and the front tab are remembered on quit. "Reopen last" reopens all of them, the front
  one first; the others load after it in their tabs. A missing file is skipped and reported in the status line.
- The crash guard covers the whole reopen: if the app died during it, the next launch does not reopen and says so.

### Commands
All in the shared registry, Actions list and Commands search, with assignable keystrokes and context availability:

| Command | Default | Available |
|---|---|---|
| Close (existing, now closes the tab) | ⌘W | no recording in that tab |
| Next tab | ⌃⇥ | more than one tab, not recording |
| Previous tab | ⌃⇧⇥ | more than one tab, not recording |
| Go to tab 1 … 9 | ⌘1 … ⌘9 | that tab exists, not recording |

⌘T stays Split at playhead; `+` (New project tab, no default key) and ⌘N
(New session) create a tab.

## Implementation

- **Engine ownership (first, behaviour unchanged):** the `tracktion::Engine`, plugin quarantine, TAP controller,
  device listener and engine settings move out of `ProjectSession` into one application-owned engine host;
  `ProjectSession` takes the engine by reference and owns only its `Edit` and document state.
  `MainComponent.cpp` (2,383 lines) is split along its existing boundaries before code is added (P03 rule).
- **Window shell:** the application window owns a project-tabs component: the tab row and one `MainComponent` per
  project, only the front one visible. Menu bar model, command target and window title follow the front tab.
- **Playback:** leaving a tab stops it and frees its playback context; entering allocates it again. Exactly one Edit
  owns a playback context at any time; device changes go to that Edit only.
- **Clipboards:** the existing per-session and per-view clipboards move to one application-owned clipboard object;
  the paste paths stay where they are, plus media copy for audio parts from another project.
- **UI:** a project-tabs component in `UI/ComposerStyleKit`, its library file `UI/Library/components/project-tabs.md`,
  and `UI/Library/views/window.md` updated in the same change.

## Acceptance

1. Automated (`Tests/`): two `ProjectSession`s on one engine open, edit, save and undo independently; switching
   frees and restores the playback context; a file already open is not opened twice; paste of MIDI and audio parts
   and automation across sessions (audio media copied, source unchanged); remembered tab list and reopen
   order; crash guard over a multi-project reopen.
2. GUI: open two projects and import a DAWproject with unsaved changes in the front tab — three tabs, nothing lost;
   switch during playback (the left tab stops, state kept); recording blocks switching; ⌘W, Quit with two unsaved
   tabs (Save all, Review each, Cancel); relaunch reopens all tabs; Next/Previous/⌘1–9 and remapped keys.
3. Listening: after switches, only the front project sounds; background projects with heavy instruments add no CPU.
4. Real-component snapshot of the tab row compared with the approved mockup.
5. CI green on the pull request.
