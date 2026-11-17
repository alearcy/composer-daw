# D05 — Audio editing

Status: CLOSED 2026-11-13 — user acceptance after listening and hand-driven checks: "Ho già verificato, chiudi
D05". Spec and mockup approved 2026-11-13 ("Approvo, fai il mockup"; "Approvo tutto"). Interview 2026-11-13. Builds on [D100](D100-MIDI-And-Audio-Tracks.md)
(track kinds; audio parts on MIDI tracks bypass the instrument), [D03](D03-Arrangement.md) (parts in the
arrangement), [D34](D34-Part-Resize.md) (edge resize), [D92](D92-Scissors.md) (split), [D16](D16-Part-Context-Menu.md)
(part menu), [D94](D94-Browser.md) (Browser panel) and [D17](D17-Commands-And-Keybindings.md) (commands).
Mockup (Claude Design, approved 2026-11-13):
https://claude.ai/artifact/YAjpNzUt5aBSYYRVLAejvM — board 1 audio parts in the arrangement (waveform, stereo, trim,
split, missing, drop ghosts), board 2 import progress, refused files and the missing-audio notice, board 3 the
Browser Audio segment and the File menu commands.

## Interview (2026-11-13)

- **Project as one file.** "Vorrei che il progetto fosse un unico file, come fa Logic." Decision: a macOS
  package, like `.logicx`. `Name.composer` is a folder that Finder shows, copies and sends as one file. Audio
  is streamed from inside it, with no extraction step. On Windows or Linux the same package would show as a
  folder with the same layout, so the format stays portable. A real single-file archive (zip) for sharing
  could be added later as an export command without changing the format.
- **Imported media is copied** into the package. The original file is never modified, moved or deleted.
- **Migration.** Existing flat `.composer` files open as they do today. The first save turns them into a
  package with the same name and extension. The original flat file is kept beside it as `Name.composer-legacy`.
- **Tempo.** An audio part is locked to real time: a tempo or meter change never moves or stretches it. That
  fits film references and director's mockups.
- **Fades** belong entirely to D70. D05 has no fades.
- **Missing media.** The part stays in place, marked missing and silent, and a Relink command fixes it.
- **Gestures.** Drag from Finder, the Import Audio command, and drag from a new Audio segment in the Browser.
- **Formats.** Compressed files (MP3, M4A/AAC, FLAC, Ogg) are converted to WAV inside the package. WAV, AIFF and
  CAF are copied unchanged. A file whose sample rate differs from the project is resampled in real time, and
  the copy keeps its original rate.

## Scope

### Project package

```
Name.composer/            package (LSTypeIsPackage; exported UTI conforming to com.apple.package)
  Project.xml             the Tracktion Edit, as today's flat file
  Audio/                  imported and converted media
```

- An audio part stores its source path relative to the package (`Audio/<file>`). Moving or renaming the
  package keeps every reference valid.
- Save writes `Project.xml` atomically, through a temporary file inside the package, the same way the flat
  file is written today. A failed save leaves the previous `Project.xml` untouched.
- **Save As** creates a new package and copies every file of the current `Audio/` into it, so undo and redo
  keep finding media. The old package is left as it was. Saving over another existing package moves that one
  to the Trash only once the new package is complete.
- **Untitled project.** Imports go to a session folder in the system temporary folder. The first save moves them into the
  package's `Audio/`. Quitting without saving discards that folder after the existing unsaved-changes prompt.
- **Open** accepts both a package and a legacy flat file. The Open dialog, recent documents and Finder
  double-click treat the package as one document.
- **Migration on first save.** The flat file is renamed to `Name.composer-legacy`, then the package is
  created at the original path. If package creation fails, the rename is reverted and the save reports
  failure.
- Files in `Audio/` that no part uses are kept. Undoing an import does not delete its file, so redo still
  works. Cleaning up unused media is out of scope.

### Import

- **Finder drag** onto the arrangement:
  - Over an audio track or a MIDI track (D100), the part starts at the drop position on the grid.
    Alt bypasses snap, as on every drag. Each file shows as a dashed `accent` ghost as long as its audio,
    the target lane is outlined in `accent`, and a 2-pixel `accent` bar marks the start.
  - Over empty space below the tracks, a new audio track is created and the part goes on it.
  - Over track kinds that cannot hold audio (FX, bus, folder, master, markers), the drop is refused and the
    cursor shows that. The status line reads, for example, "FX tracks don't hold audio parts".
- **Import Audio…** command (registry, Actions list, Commands search, assignable keystroke). It opens a file
  chooser and imports onto the selected track at the playhead. With no suitable track selected, it creates a
  new audio track. It is in the File menu, the empty-space menu and the context menu of audio and MIDI tracks.
  No default keystroke; the user can assign one.
- **Browser Audio segment** (extends D94). It lists audio files under folders the user adds, with the same
  per-segment search as the other segments. The folders are per-user settings, not project data. Rows follow
  the PluginList pattern, captioned with length and format, with rate and channels in the tooltip. A
  top-level folder's menu offers Show in Finder, Rescan Folder and Remove Folder from Browser; removing a folder
  touches no file. Rows drag onto the arrangement with the same rules as a Finder drag, and Return imports
  the selection onto the selected track at the playhead. Auditioning from the Browser is out of scope.
- **Several files at once.** Every file starts at the same drop position. The first goes on the target
  track; the others go on new audio tracks created directly below it, in the order they were dropped. This
  matches lining up stems.
- **Copying and conversion** run off the message thread. Each file waits at its place as a pending part with
  a progress fill. An import that takes longer than about half a second also opens a call-out from the first
  pending part that lists each file's state. Cancel or Escape removes whatever that import had already
  written. When the import completes it becomes one undo step, and the call-out closes.
- **Duplicate source.** Importing the same file again (same size and content hash) reuses the existing copy.
  A different file with the same name gets a numeric suffix (`Name 2.wav`).
- **Refused files.** Unsupported or unreadable files, and files with more than two channels, are reported
  after the import, in one call-out that lists each file and its reason. The other files in the same drop
  still import.
- Compressed sources are decoded to 32-bit float WAV, so decoded peaks above 0 dBFS are not clipped.

### Audio parts in the arrangement

- The part keeps the MIDI part grammar: the track colour fill, the name top left, and the same selection
  outline as a MIDI part. The waveform replaces the notes, painted in `foregroundFor(fill)` at 75 %. A stereo
  file shows each channel in its own half from the Big height (76) upward, and one combined waveform below that.
- **Move** works like MIDI part moves: grid snapping, Alt for a free move, and moving to another track. An audio part cannot land on a track that refuses audio, following the drop rules
  above.
- **Trim** uses the D34 edge drag. Trimming the left edge moves the start offset into the file, so audio
  does not shift in time. While the left edge is dragged, the trimmed-away audio shows at 22 % on the canvas,
  and a `peacock` readout gives the new start and the offset into the file. Neither edge can go past the start
  or end of the source file. The part has no
  looping.
- **Split** uses the D92 scissors and the existing split command. Both halves keep their file positions, so
  the result plays sample-identically to the unsplit part.
- **Copy, paste, duplicate, delete and rename** reuse the existing part commands, and their behaviour does
  not change. An audio part pastes only into the project it was copied from: elsewhere its `Audio/` reference
  would name another file (the refusal says to import the file there instead).
- **Time lock.** An audio part keeps its start time in seconds through tempo-track and meter edits. Tracktion's
  tempo edits remap every clip onto its beats (`EditTimecodeRemapperSnapshot`, `TempoSetting::setBpm`); the
  session restores audio parts' positions and offsets inside the same undo step (`AudioTimeLock`) in every
  tempo and meter path: the tempo track, the BPM field, tap tempo and conductor passes, time signatures.
- **Double-click** on an audio part opens no editor in D05. A dedicated audio editor is later work (D73 and
  after).

### Missing media

- On open, a part whose source cannot be found stays in place with its length and plays silence. It is drawn
  with an outline in the track colour on a 20 % fill, without a waveform, and the warning glyph with
  "Not found" in `danger`.
- A notice in the D88 quarantine-notice box reports the missing files once on open. It lists File, Parts and
  Last location, with Later and the primary Relink… (Return). The status row keeps the one-line form
  ("2 audio files are missing in this project.").
- **Relink Missing Audio…** command (registry, as above; File menu, disabled when nothing is missing). It
  asks for one file. When the user picks a
  replacement, the same folder is searched by file name for the other missing files, and every match is
  relinked. Relinked files are copied into the package like an import.
- A replacement that is shorter than a part's used range is accepted. The part keeps its length and plays
  silence past the end of the file, and the notice says so.

## Refinements (interview 2026-11-13; spec and board 4 approved 2026-11-13, "Approvo, implementa")

Mockup: board 4 of the same canvas ("File details and waveform zoom").

- **Interview.** After the composer's checks: "nel browser vorrei avere più info di ogni singolo file audio,
  come ad esempio bit e sample rate"; "vorrei poter ingrandire la forma d'onda visualizzata dentro una parte
  audio". Decisions: a details panel rather than longer captions; a vertical (amplitude) zoom, global, from
  "un piccolo pulsante a icona posizionato tra i + e - di zoom vert e oriz, che se cliccato compare uno slider".

### Browser › Audio details

- A panel at the foot of the Audio segment, under the list, replaces today's one-line path footer. It
  describes the selected file: name, then Format, Rate, Channels, Length, Size, and the folder path last.
- **Format** is the format and the sample format read from the header: "WAV · 24-bit integer",
  "AIFF · 16-bit integer", "WAV · 32-bit float", "FLAC · 24-bit integer". MP3, M4A/AAC and Ogg read
  "compressed", with the note "Converted to a 32-bit float WAV on import".
- **Rate** in kHz. A rate other than the one the project plays at carries the warning glyph in `solo` and
  "Project runs at 48 kHz: resampled".
- **Channels**: Mono, Stereo, or "N · can't be imported" in `danger` above two channels.
- **Length** in hours, minutes, seconds and milliseconds; **Size** on disk (kB, MB, GB).
- Several files selected: the count, the total length and the total size. No file selected (or a folder
  row): "Select a file to see its details." An unreadable file shows its name, size and "Unreadable".
- Row captions (length · format) and the row tooltip are unchanged. Details are read from the header only,
  cached with the caption, and reread on Rescan.

### Waveform zoom

- One display scale for every audio part in the arrangement, from ×1 to ×16 (revised 2026-11-13: "l'aumento
  della waveform non deve essere proporzionato al gain, deve essere solo visivo"). It is a drawing factor, not
  a gain: it is never shown or stored in dB, and playback, rendering and part gain are untouched. MIDI parts,
  missing parts and the piano roll are unchanged; the left-trim preview follows it. Peaks that pass a part's
  (or a channel half's) edge are flattened at it.
- A 14-pixel glyph button fills the empty corner of the arrangement's scroll bars (under the vertical +,
  beside the horizontal +): the audio-track waveform glyph in `secondary` at ×1, `accent` above it. The
  piano roll's corner stays empty. Its tooltip reads "Waveform zoom ×4" with the live binding.
- A click opens a call-out anchored on the glyph, titled "Waveform", with a vertical kit fader (×1 to ×16,
  scaled logarithmically so each doubling has the same travel) and its readout ("×4", "×2.5"). The drawing
  follows the fader live; Escape or a click outside closes it and keeps the level. Double-click or
  Option-click resets to ×1.
- Commands (registry, Actions list, Commands search, assignable keystrokes, no defaults): Waveform Zoom…
  (opens the call-out), Waveform Zoom In and Waveform Zoom Out (to the next step of ×1, 1.5, 2, 3, 4, 6, 8,
  12, 16), Reset Waveform Zoom. In and Out are disabled at their limits, Reset at ×1.
- The scale is document view state saved with the project, like the arrangement zoom (`composerWaveformZoom`,
  the factor). A project without it opens at ×1. Changing it is not an undo step and does not mark the
  project changed.

### Acceptance

- Browser › Audio shows the correct format, sample format, rate, channels, length and size for a 16-bit
  AIFF, a 24-bit WAV, a 32-bit float WAV, a FLAC and an MP3; a 44.1 kHz file in a 48 kHz session shows the
  resampling flag; a 6-channel file shows the refusal; a multi-selection shows totals.
- Raising the waveform zoom enlarges every audio part's waveform and nothing else; the rendered audio is
  sample-identical before and after. The level survives save and reopen; a project without it opens at ×1.

### Refinements: implementation and validation (2026-11-13)

- **Code:** `AudioFileList` (`Details` read with the caption, `detailLines()`, the panel in place of the path
  footer); `ProjectSession::waveformZoom`, `setWaveformZoom`, `waveformZoomStep` (`composerWaveformZoom`, saved
  and restored with the document view state); `ZoomScrollBars::setCorner`; `Arrangement` (the corner glyph,
  `showWaveformZoom`, `setWaveformZoom`, each channel area clipped while `AudioThumbnail::drawChannel` scales it);
  `WaveformZoomView` in `AudioImportViews.h`; four commands in `MainCommands.cpp` (`CommandChecks` counts 445).
- **Differences from board 4:** the converted-file note also shows for FLAC, which is converted too; the call-out's
  marks are ×1, ×2, ×4, ×8, ×16 at their real positions on the log scale (the board drew three).
- **Automated:** `rtk proxy cmake --build build-tracktion-matched -j8`; `rtk proxy ctest -j4` in
  `build-tracktion-matched`: 20/20 passed; `build-style-kit` 1/1.
  - `AudioEditingSession`: the steps ×1 … ×16, a value between steps, the clamps (×40, ×0.25, NaN), no undo step
    and no modified mark, saved as `composerWaveformZoom`, reopened at ×4, a document without the attribute opens
    at ×1.
  - `AudioEditingUI`: the glyph in the corner, its tooltip and state; command availability at ×1 and above; In,
    Out, Reset; the call-out's fader (live, log₂ travel, reset value), its readout, closing keeps the scale; the
    audio parts redraw larger and a missing part does not change. The details panel for a 24-bit WAV, a 32-bit
    float mono WAV, a 16-bit AIFF, another rate (the flag), a 6-channel WAV (the refusal), an AAC `.m4a` made by
    `afconvert` (compressed, the conversion note), a FLAC (24-bit, the note), a multi-selection's totals and the
    empty hint.
  - `AudioEditingPlayback`: the render at ×16 is sample-identical to the render at ×1.
- **Real-component snapshots:** `browser-audio-details.png`, `waveform-zoom.png`, `waveform-zoom-callout.png`
  compared with board 4.
- **App:** the Debug app built and launched with `open -n`; its process was verified. No gesture was driven by
  hand, and an MP3's details were not checked (no MP3 encoder on macOS; MP3 reads through the same Core Audio path
  as the AAC file).

## Out of scope

Fades and crossfades (D70), time stretch (D71, D75), strip silence, normalise and reverse (D72), audio
quantise (D73), takes and comping (D76), gain-trim automation (D77), audio recording to disk (D106). Also out:
auditioning in the Browser, placing a file at its BWF timestamp, audio from video files, files with more than
two channels, cleaning up unused media, and exporting the project as a single-file archive.

## Acceptance

- Arrange an audio reference with two MIDI parts on one MIDI track and one audio track. Save, quit, reopen,
  and find the arrangement intact: positions, trims, splits and track assignments.
- A legacy flat `.composer` opens, saves as a package, keeps the `-legacy` backup and reopens identically.
- An MP3 reference imports, converts and plays in sync with MIDI. A 44.1 kHz WAV in a 48 kHz project plays at
  the correct pitch and length.
- Changing the tempo track does not move an audio part.
- Moving the package in Finder and reopening it keeps every part online. Deleting a file from `Audio/` shows
  that part as missing, and Relink restores it.

## Implementation

- `Source/ProjectPackage.h`: package paths, `Audio/` references, the all-or-nothing save with migration,
  backup and rollback. `ProjectSession::save` writes through it; `open`, `openAsync`, the recent list, the
  startup chooser and the loading screen read `Project.xml` inside a package or a legacy flat file. The Edit's
  `filePathResolver` resolves `Audio/<file>` against the media root (the package, or the untitled folder).
- `Source/AudioMedia.*`: probing (unlisted, unreadable, empty and more-than-stereo files are refused with a
  reason) and the `ImportJob` thread: copy or 32-bit float WAV conversion under a hidden temporary name,
  renamed when complete; reuse by size and content hash (a converted WAV records its source's hash); cancel
  removes what the job wrote.
- `Source/ProjectSessionAudio.cpp`: audio part views, the left trim, import and relink (polled by the window,
  finished on the message thread as one undo step), missing media, the real-time lock, the Browser folders.
  `parts()` lists audio parts (`PartInfo::audio`, `missing`); `selectedParts()` keeps the MIDI ones for the
  editor and the MIDI functions, `selectedArrangementParts()` and `activeArrangementPart()` serve the
  arrangement's part actions. Move, resize, split, copy, paste, duplicate, delete and rename take audio parts.
- Window: `Arrangement` (waveforms through `juce::AudioThumbnail`, missing state, trims, Finder and Browser
  drops with ghosts, the pending import and its call-out), `AudioImportViews.h`, `AudioFileList` (Browser ›
  Audio), the kit `NoticeBox` (D88's box, moved into the kit for its second user), File menu, track menu and
  empty-space menu rows, Finder's open-document requests (`anotherInstanceStarted`), the exported UTI and
  document type in `Info.plist` (`LSTypeIsPackage`, conforming to `com.apple.package`).
- Commands (eight, registry with assignable keys, no defaults): Import Audio…, Relink Missing Audio…, Cancel
  audio import, Browser: Audio, Browser: Add audio folder…, Remove audio folder, Rescan audio folder, Show
  audio folder in Finder.

## Resolved points and differences from the mockup

- Selection: the app's part grammar is a 1-pixel `foregroundFor` outline without end handles; audio parts use
  it unchanged (the board drew a white outline with handles).
- "Tall" on board 1 is the Big preset (76 px) in the app.
- "New audio track" ghost rows are Normal height (38), not the board's 56.
- A file drag's cursor belongs to the system: a refused target shows a `danger` chip by the pointer instead,
  and the status line repeats it on drop.
- The import call-out is kept inside the visible timeline, its arrow moved to the pending part.
- The drag badge ("N files · bar B") shows with several files only.
- The Browser's folders start folded; a search opens the folders holding a match.
- In the File menu, Import Audio… and Relink Missing Audio… follow Close (the board's File menu had no Close).
- The paste refusal across projects is a rule found during implementation (see above).

## Validation (2026-11-13)

- **Automated:** `rtk proxy cmake --build build-tracktion-matched -j8`; `rtk proxy ctest -j4` in
  `build-tracktion-matched`: 20/20 passed; `build-style-kit` 1/1.
  - `AudioEditingSession` (`ProjectSessionTests --audio-editing`, fails on any JUCE assertion): import into the
    untitled folder, the pending item, no save while importing, one undo step, redo; first save makes the
    package and removes the untitled folder; reopen; a moved package keeps its parts online; duplicate reuse
    and `Temp mix 2.wav`; refused files with reasons (6 channels, not audio), nothing importable fails at once;
    FLAC to 32-bit float WAV at its own rate, sample-exact; a new track named after the file; reuse of a
    conversion; three files onto a MIDI track land on new audio tracks below in order, one undo; cancel leaves
    nothing; left trim moves start and offset, stops at the file's start; the end stops at the file's end;
    split keeps file positions; move onto a MIDI track, refusal on an FX track (drop and move); copy/paste onto
    a MIDI track keeps length and offset; duplicate follows in time; rename; delete; time lock through the
    tempo track, the BPM field and a meter change, and their undo; missing files listed once with parts and
    tracks; relink finds the other file by name, reports the shorter one, copies into the project; paste into
    another project refused; a legacy flat file opens, saves as a package with `-legacy`, reopens identically;
    a save that cannot create the package leaves the legacy file untouched.
  - `AudioEditingUI` (`ProjectSessionTests --audio-editing-ui [folder]`): imports through the window onto each
    target; the audio part menu (Copy, Rename, Duplicate, Delete, Paste); double-click opens no editor;
    Cmd-D and Backspace act on the selected audio part; the left trim band, its preview, readout and one-step
    undo; Finder drop ghosts on a track at the snapped beat with new-track rows; leaving clears them; a drop
    on an FX track is refused with its reason; the pending import's call-out and Cancel; the refused-files
    call-out; command availability (Relink while missing, Cancel only while importing); the missing-audio
    notice rows and Escape; Browser › Audio rows, captions, tooltip, drag description, search, folder target,
    Return import onto the selected track, removing the folder touches no file.
  - `AudioEditingPlayback` (`TransportTests --audio-editing`, fails on any JUCE assertion): a split off the
    grid renders sample-identically to the whole part (noise, 32-bit float); a left trim leaves the rest of
    the audio sample-identical; a 44.1 kHz impulse plays at 0.5 s in a 48 kHz render and the part is 1.0 s
    long; an imported reference renders in sync with a MIDI note through an instrument; after halving the
    tempo the MIDI note moves with its beat and the audio impulse stays at its sample.
  - Updated for the package format: tests that read a saved document raw now read `Project.xml`
    (`ArticulationDirectionChecks`, `AutomationChecks`, `FileImportChecks`, `MasterTrackChecks`,
    `QuarantineChecks`, `RackPerformanceChecks`, `TrackCreationChecks`, `TrackHeightChecks`, `TrackKindChecks`,
    `TrackRoutingChecks`, `ProjectSessionTests`, `ChromeAndToolsChecks`); `CommandChecks` counts 441 actions;
    the File menu and the empty-space menu list the new rows; `parts()` counts audio parts.
- **Real-component snapshots** (`UI/Library/snapshots/`): `audio-parts.png`, `audio-trim.png`, `audio-drop.png`,
  `audio-import-progress.png`, `audio-refused.png`, `audio-missing-notice.png`, `browser-audio.png`, compared
  with boards 1–3; the differences are listed above.
- **App:** the Debug app built with the merged `Info.plist` (`LSTypeIsPackage` true, `com.apple.package`) and
  launched with `open -n`; its process was verified. No gesture was driven by hand.
- **Listening / hardware and hand-driven GUI (user, 2026-11-13):** "Ho già verificato, chiudi D05" — covering
  the reference in sync with MIDI parts, an audio part on a MIDI track beside the instrument, the package in
  Finder, the native Open and Save dialogs, Finder and Browser drags, and the MP3 and M4A paths.

## Risks

- Persistence change: reviewed in this session (atomic `Project.xml`, migration rollback, the set-aside package
  trashed only after success, saving refused during an import, the job's files kept only when it completes).
  A second, independent review is still advisable before release.
- Save As copies the whole `Audio/` folder on the message thread: a large project blocks the window while it
  copies.
- The native dialogs and Finder treat the package as one file only through the exported UTI, which macOS
  registers from the installed app: an unregistered build shows the package as a folder.
- Tracktion's relative-path heuristics are bypassed: references resolve only through the session's resolver.
- Untitled media lives in the system temporary folder until the first save; a crash before then loses it.

## Refinement: smooth waveform (2026-11-14)

Mockup (Claude Design, variant A approved 2026-11-14, "Approve A"):
https://claude.ai/artifact/LrruWW7ssXFAu4AACZuzpf — "Audio part waveform · now vs proposed".

- The composer asked for a waveform "più moderna e morbida e non frastagliata". JUCE's
  `AudioThumbnail::drawChannel` draws one 1-pixel min/max line per pixel column, which reads as a comb.
- An audio part's waveform is one filled, anti-aliased outline through each pixel column's peaks: a 3-column
  max, then a 5-column average, joined by quadratic curves through the midpoints between columns. Transients
  keep their height. Silence shows as a hairline at the centre.
- From the Big height each channel keeps its own half and the seam. Below it, the channels draw as one
  combined envelope (the widest peak of any channel per column), not overlapping shapes.
- Colour, alpha, waveform zoom, part gain, reverse, the trim preview and flattening at the area's edge are
  unchanged. Variant B (an RMS core) was not chosen.

## Refinement: waveform loading and zoom speed (2026-11-14)

- Reported: a reopened project took seconds to draw its waveforms, and ⌘-wheel zoom moved in jumps.
- Waveforms come from Tracktion's `SmartThumbnail` (`ProjectSession::createWaveformThumbnail`) instead of
  a private `juce::AudioThumbnail` cache. A finished overview is saved in the engine's
  `Temporary/thumbnails` folder and read back on the next open; a file newer than its overview is read again.
- A horizontal ⌘-wheel zoom applies each event's delta at once as a fractional step (×1.25 per 0.05 of
  delta), in one rescale per event, instead of whole ×1.25 steps; buttons, commands and the vertical zoom
  keep whole steps. The piano roll shares it through `ZoomScrollBars`.
- Evidence: `ProjectSessionTests --audio-editing-ui` checks that a finished overview is saved and that a
  second thumbnail of the same file is complete within 100 ms; the full `ctest` suite passes. A Debug zoom
  step on the D05 fixture measured 2.8 ms of refresh and 6.3 ms of full-window paint (temporary timing,
  not kept). Trackpad feel in the running app is not verified by these checks.
