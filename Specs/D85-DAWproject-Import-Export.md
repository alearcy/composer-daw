# D85 — DAWproject import and export

Status: approved 2026-12-02 (no mockup: the report reuses the kit dialog); implemented, manual checks in the target
DAWs open. Includes the coverage probe planned as E05.
Builds on [D05](D05-Audio-Editing.md) (project package and media), [D17](D17-Commands-And-Keybindings.md)
(commands), [D108](D108-Session-Recovery.md) (untitled documents) and [D110](D110-Project-Templates-And-Track-Presets.md)
(untitled document from foreign content, missing plugins as on open).

## Goal

Exchange projects with Cubase / Nuendo, Studio One, Bitwig and Reaper (through its extension) in both directions
through the open DAWproject format (`.dawproject`, a ZIP with `project.xml`, `metadata.xml`, audio and plugin
states). Standard content travels as standard DAWproject; Clef-only content is flattened into standard content
where it can be, and everything that cannot travel is listed in a report.

## Implementation

Clef's own reader and writer, not Tracktion's `project/dawproject` module (not used, not patched).

- Format authority: the open DAWproject specification (`github.com/bitwig/dawproject`, MIT), version 1.0, its
  `Project.xsd` and `MetaData.xsd`. The schema revision is pinned in `cmake/fetch-dependencies.sh` and used only
  by tests.
- Built on JUCE only: `juce::XmlElement` for the documents, `juce::ZipFile` / `juce::ZipFile::Builder` for the
  archive. No new dependency.
- The writer reads the Clef document directly (session model and Edit state), so flattening happens while
  writing; the open document is never modified.
- The reader builds the new document through Clef's own model code (the same track, part, plugin and map
  creation the app uses), so an imported project is a normal Clef document from the start.
- Times: DAWproject `beats` and `seconds` time units are both read, converted through the imported tempo map;
  Clef writes beats for MIDI and arrangement content and the unit the audio part uses for audio content.

## Export — File › Export DAWproject…

- Asks for a path (`*.dawproject`, default name the project name). Overwrite asks first. The open document is
  unchanged, keeps its path and its undo history.
- Audio used by exported parts is embedded; plugin states are embedded.
- Flattening of Clef-only content:
  - **Articulations (D63)**: each part's notes are written as they are played — each articulation span's Sends
    (keyswitch notes 1/16 beat long, CC, bank and program changes) 1/64 beat before the span, and the span's
    channel on its notes; articulation lanes themselves are not exported.
  - **Transposition lane (D78)** and global transposition: applied to the exported notes.
  - **Chord track (D06)**: a MIDI track "Chords" at the top, one part per chord span, with the chord's
    playback voicing.
  - **Arrangement track (D53)** sections: exported as markers named after the section.
  - **Takes (D66, D76)**: only the active take or comp is exported.
  - **Frozen or disabled tracks (D81, D83)**: exported with their live plugins and parts, not the frozen file.
  - **Clef internal plugins** (`composer*`: channel mute, input trim, width, master mono, …): not exported as
    devices; a non-neutral input trim, width or master mono is reported. Part gain (DAWproject has no clip gain)
    and reversed audio are reported.
  - **Marker tracks** are merged into the one marker list; range markers keep their start; loop and punch
    locators are reported.
  - **Curved automation** is written with straight segments; region automation is reported.
  - **Racks / FX composer (D59)** and macros: not representable; reported with the track name.
- After writing, a report lists what was flattened and what was not exported, grouped by kind with track and
  part names. Nothing lost → a status-line notice only.

## Import — File › Import DAWproject…

- Asks to discard unsaved changes as New does, then opens the file as a new **untitled** document (D110 rules:
  first Save asks for a path, not added to recent sessions until saved, recovery as any document).
- Audio in the archive is copied into the untitled document's `Audio/`; references are rewritten.
- Malformed or unsupported archives (missing `project.xml`, unknown version, broken XML) fail with a message;
  nothing is created.
- Plugins are matched to the installed ones by VST3 class ID, AU identifier or name and vendor; their state is
  converted (a `.vstpreset` becomes the plugin's JUCE state). A plugin not installed stays on its channel with
  its settings as a missing plugin, as on project open, and is reported.
- A report lists what was not imported or was changed (unknown device kinds, unsupported clip types, scenes /
  clip launcher content, time conversions). Nothing lost → a status-line notice only.

## Coverage (the E05 probe)

Measured by the DawProject test (Clef → file → Clef, and a hand-written file shaped like another DAW's); the
"file → Clef" column per target DAW stays open until a file exported there is imported (evidence):

| Content | Clef → file | file → Clef | Clef → Clef |
|---|---|---|---|
| Tracks, names, colours, order, folders | kept; a folder bus is the folder track's channel | kept (fixture) | kept |
| MIDI parts and notes (pitch, velocity, length, channel) | kept; transposition applied | kept (fixture) | kept |
| MIDI CC, pitch bend, aftertouch, program change | kept, inside the clip | CC kept (fixture) | CC and pitch bend kept |
| Audio parts: offset, length, gain, fades, loop | offset, length, fades kept; gain lost; stretch as warps | offset, length, fades kept (fixture) | kept, file copied into `Audio/` |
| Tempo and meter maps | kept | kept (fixture) | kept |
| Markers and locators | markers kept; ranges → start; sections → markers; locators lost | kept (fixture) | as markers |
| Volume, pan, mute, solo | kept | kept (fixture) | kept |
| Sends and buses, master | kept | master devices kept | sends kept |
| Track and plugin automation | volume, pan, mute, sends, numbered plugin parameters | not measured | pan kept |
| VST3 / AU / CLAP instruments and effects with state | VST3 preset, AU state | a missing VST3 kept as missing (fixture) | not measured (no plugin on CI) |

Each cell reads kept / changed (how) / lost. "file → Clef" needs one reference file exported by each target DAW
that the composer has; until then the fixture column stands for it.

## Commands

Registry, Actions list, Commands search, assignable keystroke (D17), live bindings in menus:
File: Import DAWproject…, File: Export DAWproject…, no default keys. Both in the File menu after Export MIDI.
Both are available with an editable document and no chooser or loading view.

## UI

The report is the kit dialog (`style::Dialog`): title "DAWproject export|import: <file>", the report grouped as
"Not carried" then "Converted", one line per kind with its details, buttons Copy Report and Close. No mockup
(decided 2026-12-02: the existing dialog is reused unchanged).

## Out of scope

Merging a DAWproject into the open project; MCP tools; export options beyond the path; video; scenes and clip
launcher; Clef → Clef lossless round trip through DAWproject (the `.clefproject` is the native format).

## Acceptance

- Automatic: every exported `project.xml` and `metadata.xml` validates against the pinned XSD; import of a
  hand-written file shaped like another DAW's (the DAWproject repository ships no example project); malformed
  archives refused; export of a rich fixture project and re-import, asserting the coverage table's kept rows;
  flattening (articulation keyswitches/CC, transposition, chords track, sections as markers, active take only);
  report contents for each lossy kind; the open document unchanged after export (dirty flag, undo, path);
  import is untitled, audio copied into `Audio/`, missing plugin handled; commands counted.
- Coverage table filled from measurement.
- Manual, per available target DAW: a Clef export opens there with notes, tempo, markers and audio in place; a
  file exported there opens in Clef. Results recorded per DAW, untested DAWs named as untested.
- GUI: menus and the report dialog in the running app.
- CI green on the pull request.

## Evidence

[History and evidence](../Evidence/D85-DAWproject-Import-Export.md).
