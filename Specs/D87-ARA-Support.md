# D87 — ARA 2 support: edit audio parts in Melodyne and other ARA plugins

Status: DONE 2026-11-14. Automatic acceptance passes; the user confirmed the GUI and listening checks with Melodyne
after two passes ("ok funziona tutto"). The slow open of ARA projects is postponed in `TECH_DEBT.md`. Interviewed and spec approved 2026-11-14 ("poi approvo e fai il mockup"), open
points 1–3 included.
Mockup (Claude Design, approved 2026-11-14, "Approvo tutto"): https://claude.ai/artifact/348XW3KKYWjvwpLsSwXPtH —
board 1 ARA parts in the arrangement (name-row badge, missing-plugin badge and tooltip), board 2 the editor panel
with the plugin, board 3 the panel when the plugin is unavailable, board 4 part menu, Commands search and the
render question.

Builds on [E02](E02-ARA-Probe.md) (Tracktion's ARA host drives Melodyne; its findings are requirements here),
[D05](D05-Audio-Editing.md) (audio parts, project package), [D14](D14-MIDI-Editor-Panel.md) (the bottom editor
panel), [D71](D71-Part-Edge-Time-Stretch.md) (edge stretch), [D72](D72-Strip-Silence-Normalise-Reverse.md)
(audio processes), [D88](D88-Plugin-Sandboxing.md) (quarantine; ARA stays in process) and
[D17](D17-Commands-And-Keybindings.md) (commands). It replaces an in-house pitch editor: none will be built.

## Interview (2026-11-14)

- **Editor**: the ARA plugin's editor lives in the bottom editor panel, where the piano roll is for MIDI.
- **Plugins**: any scanned ARA 2 plugin can be chosen; only Melodyne 5 is installed and verified.
- **Activation**: per part. A command puts the selected audio parts in ARA; another takes them out.
- **Coexistence**: edge stretch is done by the ARA plugin; fades, slip and gain stay the DAW's. A process that
  cannot run on an ARA part asks to render the part first.
- **Leaving ARA**: two commands — render to audio (edits kept in a new file) and remove (edits discarded).
- **Missing plugin**: the part plays its original audio and is flagged; its ARA state is kept.
- **Appearance**: the part shows a badge with the plugin's name; the waveform stays the original file's.
- **Alignment tools**: enabled by design (one ARA document per project per plugin), declared unverified.

## Goal

A composer corrects the pitch and timing of a recorded voice or solo instrument without leaving the project:
select the part, open it in Melodyne in the editor panel, edit, and hear the result in context at once.

## Behaviour

### Entering ARA

- **Edit with ARA plugin** (`audio.ara.edit`): on one or more selected audio parts. With one ARA plugin
  scanned it is used directly and the menu item reads "Edit with Melodyne"; with several the item is a submenu
  of plugin names and Commands search lists one entry per plugin. Unavailable with no ARA plugin scanned, with
  no audio part selected, or when every selected part is already in ARA with that plugin.
- Entering ARA is one undo step for all selected parts. The parts keep position, length, offset, fades, gain,
  colour and name. The editor panel opens on them.
- A stretched part (D71) keeps its length: the stretch ratio is handed to the plugin, which now does the
  stretching. A reversed part (D72) is already a rendered file and enters ARA as that file.
- Parts already in ARA with a different plugin are switched only after a confirmation, because that discards
  their edits in the first plugin (undoable).

### Editing

- Double-click on an ARA part, or **Open editor** with it selected, shows the plugin's editor in the bottom
  panel; double-click on a non-ARA audio part keeps its current behaviour.
- The panel shows one editor per ARA plugin. Selecting ARA parts in the arrangement tells the plugin which parts
  are selected, so its view follows the arrangement; parts of several tracks can be shown together when the
  plugin supports it.
- The panel has a header with the plugin's name and the detach button of the kit; detaching moves the editor to
  a floating plugin window (D08's window), re-attaching puts it back.
- The editor needs a minimum height the plugin dictates. The panel grows to it when opened and cannot be
  dragged smaller while the editor is shown; the previous height returns when the panel shows MIDI again.
- Keyboard: while the plugin's editor has focus, keys go to the plugin, except the transport keys the DAW keeps
  (play/stop, record, locate) as D17 defines for plugin windows.
- Edits made in the plugin are heard immediately on playback and are part of the project's state. They are
  saved with the project and restored on reopen. They are **not** steps in the DAW's undo history: the plugin
  keeps its own undo, as in every ARA host. The DAW's undo covers entering, leaving, moving, trimming,
  stretching and deleting the part, and restores the plugin's edits with it.

### Arrangement operations on an ARA part

- Move, copy, duplicate, split, trim, slip (D104), fade and crossfade (D70), gain, mute, colour and rename work
  as on any audio part. A copy carries its own copy of the plugin's edits.
- Edge stretch (D71): same gesture and limits; the plugin stretches, no proxy is rendered.
- Reverse, strip silence and normalise (D72) on an ARA part ask: "Render ARA edits first?" — Render and
  continue, or Cancel.
- Signal order: plugin output, then the part's gain and mute, then its fades. A per-note gain set in the
  plugin and the part's gain therefore add up and never overwrite each other; Render ARA to audio writes the
  plugin's output only, and the part keeps its gain and fades as editable values.
- Tempo, meter and key changes reach the plugin. A part stays where the DAW puts it; the plugin does not
  re-stretch content by itself when the tempo changes.

### Leaving ARA

- **Render ARA to audio** (`audio.ara.render`): renders each selected ARA part through the plugin into a new
  file in the project package, at the file's sample rate and channel count, and replaces the part with a normal
  audio part on that file, same position, length, fades and gain. One undo step; undo restores the ARA part
  with its edits.
- **Remove ARA** (`audio.ara.remove`): the part returns to the original file and the plugin's edits are
  discarded. One undo step; undo restores them.

### Appearance

- An ARA part shows a badge with the plugin's name in its header strip; the waveform is the original file's.
- **Missing or quarantined plugin**: the part plays the original file, its badge takes the `danger` treatment
  D88 uses for a damaged slot, and its tooltip names the plugin. The ARA state stays in the project untouched
  and becomes live again when the plugin is available. Opening the editor shows a notice in the panel instead
  of an editor. Remove ARA stays available; Render ARA to audio does not.

### Commands

`audio.ara.edit`, `audio.ara.render`, `audio.ara.remove` go through the shared registry: Actions list, Commands
search, assignable keystrokes, the part context menu (D16) and the native menu bar (F05), with live bindings
and context-aware availability. No default keystroke.

## Invariants

- Tracktion's ARA host and model only; no Tracktion or JUCE patch. The app builds with
  `TRACKTION_ENABLE_ARA=1` and `JUCE_PLUGINHOST_ARA=1` and the ARA SDK pinned as in E02; the SDK path becomes
  a required configure option for the app, documented where the build is.
- An ARA part never uses a stretch proxy (`setUsesProxy(false)`, E02 finding); leaving ARA restores proxy use.
- ARA plugins are always hosted in process (D88). A crash guard entry is written before an ARA plugin is
  instantiated, so D88's quarantine catches a plugin that brings the app down on open.
- All ARA model changes happen on the message thread. The audio callback never blocks on them: while the
  document is being edited the part outputs silence for that block (Tracktion's try-lock), never a glitch
  elsewhere, and no allocation or lock is added to the callback.
- Offline render (D80 later) and the D72 render path read ARA parts through the plugin.
- Project compatibility: ARA state lives in Tracktion's Edit state inside the `.composer` package. A project
  without ARA parts is byte-compatible with today's; no schema bump. A project with ARA parts opened by a
  build or computer without the plugin keeps that state on save.

## Edge cases

- Recording takes (D76 later) and MIDI parts: the commands are unavailable.
- An ARA part whose source file is missing (D05) shows the missing-media state first; ARA resumes with the file.
- Deleting the last ARA part of a plugin closes its editor; the panel returns to its previous content.
- Plugin analysis in progress: the part plays through the plugin as soon as the plugin allows; no DAW progress
  UI beyond what the plugin shows in its editor.
- Two parts on the same file each get their own edits (separate audio modifications).
- Rescanning plugins while ARA parts exist does not drop their state.

## Acceptance

Automatic (app tests, skipped — never passed — when Melodyne is not installed):

- Entering ARA on a part keeps position, length, offset, fades and gain, disables its proxy, and is one undo
  step; undo and redo restore the non-ARA and ARA states.
- An ARA part renders offline with signal where the part sits; moving it moves the signal.
- Save and reopen restores ARA parts with their plugin and the same analysed notes without re-analysis.
- Edge stretch of an ARA part to 150 % yields rendered signal 1.5 times as long, with no proxy file created.
- Render ARA to audio produces a normal part on a new file inside the package whose content matches the ARA
  render within tolerance; undo restores the ARA part.
- Remove ARA returns a normal part on the original file; undo restores ARA.
- With the plugin description made unavailable, the project opens, the part plays the original file, is flagged,
  and a save keeps the ARA state.
- Command availability follows the selection for the three commands; each appears in the registry.

GUI (the user, with Melodyne):

- Editor in the bottom panel shows the part's notes; detach and re-attach work; the panel restores its height.
- Listening: a note raised in the plugin's amplitude tool is louder than its neighbours; lowering the part's
  gain then lowers all notes together and keeps that difference.
- A pitch drag is audible on playback; the plugin's cursor follows the transport; selecting another ARA part in
  the arrangement changes the plugin's view.
- Badge, missing-plugin treatment, menus and tooltips match the approved mockup (real-component snapshot
  compared before visual acceptance).

Not verifiable here, declared as such: alignment plugins (VocAlign, Auto-Align), any ARA plugin other than
Melodyne 5, AU ARA, Windows.

## Out of scope

In-house pitch or timing editor; drawing analysed notes on the part; audio-to-MIDI from ARA notes; ARA on
tracks instead of parts; chord and key exchange beyond what Tracktion's host already sends; D75 algorithm choice
for ARA parts; freeze and bounce (D81, D82).

## Open points for approval

1. Plugin edits are outside the DAW's undo history (standard ARA behaviour). The alternative, snapshotting the
   plugin's archive on every change, is heavy and fights the plugin's own undo.
2. The ARA SDK becomes a required build dependency of the app, not an option.
3. No default keystroke for the three commands.

## Implementation (2026-11-14)

- **Build**: `ARA_SDK_DIR` is required whenever `TRACKTION_ENGINE_SOURCE_DIR` is set (root `CMakeLists.txt`);
  `ComposerSession` defines `JUCE_PLUGINHOST_ARA=1 TRACKTION_ENABLE_ARA=1`. Documented in
  `Research/TracktionProbe/README.md`.
- **Model** (`Source/ProjectSessionAra.cpp`): a part is in ARA when its clip's stretch mode is `ara` and it names
  the plugin. `editWithAra`, `renderAra`, `removeAra`, `reconcileAra`, `araEditorPlugin`, `showAraSelection`.
  Only VST3 ARA plugins are offered: Tracktion's host binds no other format.
- **Unavailable plugin**: the part is *dormant* (`composerAraDormant` on the clip, set and cleared without undo):
  the clip keeps `araPluginDescription`, plays through the normal stretcher, and wakes when the plugin is back
  (project open, plugin scan, quarantine change, undo/redo). The Edit's `ARADOCUMENT` is kept by Tracktion.
- **Render ARA to audio**: the part is copied with its ARA archive into a scratch Edit and rendered there (no
  gain, fades, track or master stage, anti-click off) to a 32-bit float WAV at the file's rate and channels,
  named "<part> ARA.wav" in the package's `Audio/`. Nothing in the project changes while it renders.
- **Copy, duplicate, split**: the copy's state carries the plugin's archive (Tracktion restores it); the source
  never keeps a stale archive.
- **Editor panel** (`Source/AraEditorPanel.h`): the embedded editor is the component Tracktion owns as the
  plugin's window (`ProjectSession::embeddedPluginEditor`), so its lifetime follows the ARA instance.
- **Commands**: `araEdit`, `araRender`, `araRemove` appended to the registry enum; part menu, Edit menu, Commands
  search (one "Edit with <plugin>" result per plugin replaces the generic row).

### Changes from the user's first GUI pass (2026-11-14)

- **Render is reversible** (asked: "as Studio One does, frozen rather than written for ever"; decisions: the same
  command returns, the badge stays fainter). A rendered part keeps its plugin, the plugin's edits and what it
  played (`composerAraRendered`, `composerAraSource/Speed/Offset/Reversed` on the clip, saved with the project).
  **Edit with <plugin>** on it restores the original file and the edits, through any trim, slip or stretch made
  since; a part reversed since must be reversed back first. **Remove ARA** on it discards the way back and keeps
  the rendered file. The name-row badge stays at 45 % ink; the tooltip ends "ARA: Melodyne, rendered". This
  replaces "Render … replaces the part with a normal audio part" above.
- **Transport keys in the embedded editor**: the plugin's native view took Space. Play / Stop, Stop and Go to
  project start are now picked up before the plugin under their live bindings (`Source/AraKeyMonitor.mm`); Record
  (a plain letter by default) stays with the plugin, which may be taking text. This narrows "record, locate" in
  Behaviour › Editing.
- **Overlays**: the plugin's native view covered the render question; the editor now hides while a question or
  Commands search shows.
- **Detach button**: shows the arrow coming back in while detached.
- **Quarantine**: there is no quarantine control in Settings › Plugins (D88 quarantines from a plugin slot). To see
  the unavailable state, load the plugin on an insert and use the slot's Quarantine plugin, or remove the plugin
  from the list.

### Changes from the user's second GUI pass (2026-11-14)

- **Detach button**: its state now updates at once when the editor is detached (it only did at the next refresh).
- **Quarantine**: an ARA plugin is in no slot, so D88's Quarantine plugin and Release plugin from quarantine now
  also act on the selected ARA part's plugin (part menu, Commands search); `quarantinePlugin` accepts a plugin
  used only by ARA parts.
- **Render loader**: an overlay with the parts' names and the kit sweep bar (moved from the D97 loading screen
  into the kit) shows while Render ARA to Audio runs.
- **Slow open** (Examples/Audio.composer, three ARA parts of 47–236 s, a 6 MB ARA archive): measured headless in
  Debug, 7.4 s to open, 7.0 s of it inside Tracktion's Edit load while Melodyne restores its document (the time
  is in Melodyne's own code; no part is re-analysed). Not changed: it is the plugin's restore, on the loader
  thread behind the loading screen.

### Findings in Tracktion's ARA host (reported, not patched)

1. Creating an ARA proxy outside an undo step writes the new plugin instance's state through the Edit's undo
   manager: an empty undo step that also ends the redo history. The app sets proxies up itself
   (`setUpAra`: new transaction, `setupARA`, `undoCurrentTransactionOnly`), which also restores the redo history,
   and does so eagerly after open, undo/redo, paste, duplicate, split and import.
2. A proxy kept alive by the playback graph after its clip stopped naming its plugin is destroyed outside an ARA
   editing scope (Melodyne reports an API violation). The app frees the playback graph around every step that
   takes a part out of ARA (`AraGraphRelease`), as D88's quarantine does.
3. Undo and redo drop a clip's proxy without capturing the plugin's edits; the app captures them before every
   undo and redo.
4. A plugin list scanned before ARA was enabled records no ARA extension: Melodyne must be removed from the list
   and scanned again once (Settings › Plugins).

### Differences from the approved mockup

- Board 2's header also holds the lower panel's existing close button, right of the detach button.
- Board 4's question is the kit notice box in a new question form (no glyph, no columns); its text ends
  "then reverses it." / "then opens Normalise." / "then opens Strip Silence.".
- The part menu's ARA group sits after Delete and before the fade rows (the board shows only the ARA rows).
- The plugin's native view is black in component snapshots; boards 2 and 3 are compared on header and notice.

### Verification (automatic)

- `ctest -R AraPlayback` (`TransportTests --ara`, with Melodyne 5.4.2): entering keeps the part and is one undo
  step; render where the part sits and after a move; 150 % edge stretch rendered by the plugin with no proxy;
  save and reopen with the same notes and no new analysis; copy and split are live ARA parts with the notes;
  two ARA parts, one leaves, redo history kept; Render ARA to audio matches the ARA render (largest difference
  below 0.02) and reverses; Remove ARA; undo of each; plugin removed from the list: opens, flagged, plays the
  original file, save keeps `ARAPLUGIN` and the description, live again when the plugin is back.
- `ctest -R AraUI` (`ProjectSessionTests --ara-ui`): registry, Commands search, availability, part menu, panel
  (embedded editor, minimum height, detach, re-attach, MIDI height back), badges, tooltips, unavailable notice,
  the render question, snapshots `UI/Library/snapshots/ara-*.png`.
- Full `ctest` in `build-tracktion-matched`: 35/35 passed.

Not verified automatically: listening, a real pitch edit carried through Render ARA to audio, copy and split
(only unedited analysis was compared), keyboard routing inside the plugin's editor, the plugin's cursor
following the transport, multi-track selection in the plugin, crash-guard behaviour with a crashing ARA plugin.

## Risks

- Embedding a plugin editor in the panel: minimum size, focus and key routing differ per plugin; only Melodyne
  is checked.
- Tracktion's ARA host is exercised here beyond the probe (copy/paste, split, stretch, undo of delete); a defect
  found there is reported, not patched.
- Real-time: ARA model edits during playback rely on Tracktion's try-lock; listening checks are required.
