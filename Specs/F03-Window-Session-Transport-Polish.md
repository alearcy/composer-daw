# F03 — Window, session and transport polish

## Status

Implemented 2026-10-28; automated regression and the GUI launch are recorded below. Native plugin
window behaviour, the GUI save-then-quit gesture and listening remain the composer's acceptance.
Requested by the composer as six fixes and improvements after using the rebuilt app: window size at
launch, editor state across reopen, no false save prompt after saving, plugin windows that stay
usable beside the project window, a second Stop that returns to the start, and a play-start dropdown
on the Play glyph.

## Scope

1. The project window opens at the full usable size of the display, with its native title bar and
   without entering a macOS fullscreen space.
2. Saving with the MIDI editor open reopens the project with the editor open on the same part, at
   the same panel height.
3. Saving and closing immediately afterwards never asks again to save the project.
4. An open plugin window stays visible above the project window while the DAW stays operable, and
   the transport stays reachable while the plugin window has focus.
5. A second press on Stop returns the playhead to the project start.
6. A caret on the Play glyph opens a dropdown that chooses where Play starts: at the playhead, or at
   the position where the previous playback run started.

Out of scope: persisting window size or position between launches, restoring the editor scroll/zoom,
preroll or count-in, a second transport surface, and any change to the plugin window's own content.

## Design decisions

### 1. Launch size

- `App.cpp` sizes the window from `Displays::getDisplayForPoint(mouse)` → `userBounds`, so the window
  fills the display that holds the pointer (falling back to the primary display) and leaves the
  menu bar and the Dock visible. No `setFullScreen`, no zoomed title-bar state: the native title bar
  stays, and the composer can resize freely afterwards.
- The resize maximum follows the launch display (`max(4096, area.width) × max(2160, area.height)`)
  so a wide display is not clipped by the old fixed cap. The minimum stays 1040 × 740.

### 2. View state saved with the document

The document now carries four view-state properties on the edit root, written only at save time:
`composerEditorOpen`, `composerEditorHeight`, `composerSelectedPart`, `composerSelectedTrack`
(`EditItemID` strings). They are:

- **not** undoable: written with `nullptr` as the undo manager, never inside a transaction;
- **not** dirtying: a reopened project is clean, and toggling the editor or resizing the panel never
  marks the project modified;
- **additive and compatible**: a document without the properties reopens with today's defaults
  (editor closed, 480-pixel panel, first part selected); schema 1 and 2 documents stay readable.

`ProjectSession::open` reads them back, restores the selected part (and, without a part, the
selected track) instead of the first part, and exposes `documentEditorOpen()` /
`documentEditorHeight()`. `MainComponent::saveDocument` pushes the live panel state with
`setDocumentViewState` before every save path, including Save As, and `openDocument` applies the
restored state before refreshing.

### 3. Dirty state after save

- `isModified()` becomes the session's own authoritative flag. Tracktion's
  `Edit::hasChangedSinceSaved()` is no longer consulted: work the app performs on its own outside the
  model — the running window's transport, MIDI and device upkeep — raises that flag within a second
  of a successful save, which is what asked the composer to save an unchanged project on quit. The
  regression in `DocumentViewChecks` reproduces it: it fails with the previous expression.
- A genuine plugin-state difference is still detected where it matters: `confirmDiscard` flushes each
  plugin's state synchronously and only marks the session modified when the flushed tree differs.
  After a save the flush is a no-op, so closing is silent.
- 2026-11-10 fix: some plugins (Kontakt 7) write different bytes on every flush with nothing changed, which asked
  to save an untouched project on quit; Kontakt also reports parameter changes by itself after loading, so those
  notifications are no signal either. A flushed difference now counts only for a plugin whose editor window was
  created since the last save, open or new document, or is showing now: the editor is where the composer changes a
  plugin's own state. A change a plugin makes with no editor open (its own MIDI learn) no longer asks to save. Host-side edits (parameters, automation, routing) dirty the project through the model as before.
- Nothing else changes: a real edit still sets `modified`, a new MIDI take still dirties the project,
  and a migrated document (added master) stays modified until it is saved.

### 4. Plugin windows

- `InstrumentWindow` (used for instruments and effect editors) floats above the project window:
  clicking the project window makes the DAW primary while the plugin stays visible, and the plugin
  never hides behind the main window.
- The floating level follows the application's activation (`Process::isForegroundProcess`, polled
  four times a second): while another application is in front the plugin returns to the normal level,
  so it does not float over other apps. macOS dialog and menu levels stay above it.
- Keys that a focused plugin window does not consume are handed to the project's command registry
  through a `ProjectSession::onPluginWindowKey` hook, so Space / Shift+Space / Home and every other
  default or user-assigned shortcut without Command, Control or Option still drives the DAW.
  Platform-modifier combinations (⌘S, ⌘Z, ⌘C…) are never forwarded, and a plugin's own text field
  keeps them because the registry suppresses single-key actions in a text context. A plugin that
  consumes a key keeps it.

### 5. Double Stop

- The first Stop press stops the transport where it is. Any further Stop press while nothing is
  playing or recording seeks to the project start (beat 0). The same rule applies through the
  `stop` command's default binding (Shift+Space), because the command runs the same button action.
- The transport position, not a click timestamp, decides: a composer who stopped a minute ago still
  gets a single press back to the start.

### 6. Play start dropdown

- `style::Icon::chevronDown` sits in a 16 × 28 caret immediately right of the Play glyph; it opens a
  small popup with the two modes, ticked for the active one, each row showing its live shortcut.
- Two appended registry commands carry the modes with descriptions and availability:
  `playModeResume` — “Play starts at the playhead” — and `playModePrevious` — “Play starts at the
  last start”. They appear in the Actions/keyboard-shortcut list and in Commands search, and both
  can be assigned a keystroke.
- **Resume** (default) is the established behaviour: Play starts at the current playhead, so it
  resumes where the transport stopped.
- **Last start** remembers the position a playback run began from. Stop leaves it in force, so Play
  replays the same passage from that anchor. Moving the playhead — ruler click or drag, Home, typed
  position, a second Stop, a part change that relocates the transport — clears the anchor, and Play
  then starts at the new playhead.
- The mode is document view state: it is saved with the project (property
  `composerPlayStartMode`) and restored on reopen, and switching it never dirties the document.

## Invariants

- One command registry. The stop glyph, the play caret menu, the command search, the Actions list
  and every tooltip resolve to registry entries; no surface calls the session for a transport
  decision on its own.
- Tracktion owns the model, the transport and the history. The play anchor is transport view state
  and is never part of a document save; only the mode string is.
- View state never enters the undo history and never changes the dirty flag.

## Validation

Evidence categories are recorded separately.

**Build.** `cmake --build build-tracktion-matched -j 6` passed with the local Tracktion/JUCE pairing,
no errors and no new warnings (the two JUCE deprecation warnings in `App.cpp` were fixed by using the
`Point<float>`/`userBounds` overloads).

**Automated.** `ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4. The new
`Tests/DocumentViewChecks.h` runs inside `ProjectSessionTests` and covers:

- save → reopen restores the editor panel (open, 612 px), the selected part and its track by
  `EditItemID`, and the play-start mode; the reopened document is clean and has no undo history;
  toggling the view state never dirties the document; a new composition returns to the defaults;
- a saved project stays clean through a Stop, a plugin flush, a real channel stage saved to disk, and
the running `MainComponent` timer: the same check **fails with the previous `isModified()`**
expression, which reproduces the composer's save-then-quit prompt and proves this fix;
- “last start” replays from the anchored start, “resume” continues from the stop position, and a
  locate clears the anchor (asserted on the transport position immediately after Play, so the check
  does not depend on the audio clock; it reports SKIPPED when the machine's clock does not advance);
- the play caret sits at the right edge of Play inside the transport row at 16 × 28, its menu
  projects exactly the two registry rows with live shortcuts and the active mode ticked, both rows
  are discovered by Commands search, and switching the mode never dirties the document;
- a Stop press while stopped returns the transport to beat 0 and leaves musical history clean;
- a plugin-window key without Command/Control/Option dispatches a registry command (loop on/off),
  while platform combinations and a text context are refused.
`Tests/ControllerLaneChecks.h` and `Tests/CommandChecks.h` were updated for the restored selection and
the two appended command IDs (88 → 90).

**GUI launch (native, rebuilt app).** The app opened from
`build-tracktion-matched/ComposerDAWApp_artefacts/Debug/Composer DAW.app`. Window bounds read back as
`(0, 30) 2560 × 1348` on a 2560 × 1440 display, i.e. the full usable area below the macOS menu bar and
above the Dock, with the native title bar and no fullscreen space. The transport showed
back-to-start, play, the caret, stop, record, loop and metronome; clicking the caret opened the
**Play starts** menu with *Play starts at the playhead* ticked and *Play starts at the last start*
below it, both showing their shortcuts. A new unmodified document quit cleanly on ⌘Q with no save
prompt.

**Not verified by automation.** The plugin-window floating level and key forwarding need a native
plugin window; the GUI save-then-quit gesture, the editor reopen in the app, the first-Stop-press
behaviour while playing, and listening are the composer's. Synthetic keystrokes through
System Events did not reach the app's text fields in this session, so the in-app save flow was not
driven end-to-end here.

**Manual acceptance.** Listening and physical timing are not affected by this task and stay under the
existing D04/D10 evidence.

## Manual acceptance

1. Launch the rebuilt app: the window fills the screen below the menu bar and above the Dock, with
   the native title bar; drag a corner and confirm it still resizes, and that the green button does
   not report a fullscreen space on launch.
2. Open a part, resize the MIDI editor panel, save, quit, relaunch and open the project: the editor
   is open on the same part at the same height, and the title shows no unsaved mark.
3. With a clean saved project, quit immediately: no save prompt. Move a plugin knob, then quit: the
   prompt appears.
4. Open an instrument window, click the project window: the DAW becomes primary and the plugin stays
   visible. With the plugin focused, press Space (play/stop), Shift+Space and Home; then type in a
   plugin text field and confirm the plugin keeps its keys. Switch to another app and confirm the
   plugin no longer floats above it.
5. Play, stop at bar 5, press Stop again: the playhead returns to bar 1.
6. Open the caret beside Play: tick “Play starts at the last start”. Play at bar 1, stop at bar 5,
   Play again: playback restarts at bar 1. Stop, click the ruler at bar 9, Play: playback starts at
   bar 9. Switch to “Play starts at the playhead”, repeat: playback resumes from the stop position.
   Save and reopen: the tick follows the document.
