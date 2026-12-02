# D85 — DAWproject import and export

Status: spec drafted 2026-12-02, awaiting approval. Includes the coverage probe planned as E05.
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
  - **Articulations (D63)**: each part's notes are written as they are played — keyswitch notes, CC and
    program changes and per-note channel added to the part; articulation lanes themselves are not exported.
  - **Transposition lane (D78)** and global transposition: applied to the exported notes.
  - **Chord track (D06)**: a MIDI track "Chords" at the top, one part per chord span, with the chord's
    playback voicing.
  - **Arrangement track (D53)** sections: exported as markers named after the section.
  - **Takes (D66, D76)**: only the active take or comp is exported.
  - **Frozen or disabled tracks (D81, D83)**: exported with their live plugins and parts, not the frozen file.
  - **Clef internal plugins** (`composer*`: channel mute, input trim, part gain, master mono, …): not exported
    as devices; part gain becomes clip gain where DAWproject has it, otherwise reported.
  - **Racks / FX composer (D59)** and macros: not representable; reported with the track name.
- After writing, a report lists what was flattened and what was not exported, grouped by kind with track and
  part names. Nothing lost → a status-line notice only.

## Import — File › Import DAWproject…

- Asks to discard unsaved changes as New does, then opens the file as a new **untitled** document (D110 rules:
  first Save asks for a path, not added to recent sessions until saved, recovery as any document).
- Audio in the archive is copied into the untitled document's `Audio/`; references are rewritten.
- Malformed or unsupported archives (missing `project.xml`, unknown version, broken XML) fail with a message;
  nothing is created.
- Missing or failing plugins behave as on project open (quarantine, placeholder).
- A report lists what was not imported or was changed (unknown device kinds, unsupported clip types, scenes /
  clip launcher content, time conversions). Nothing lost → a status-line notice only.

## Coverage (the E05 probe)

Measured before the flattening work is built, recorded in this table and its evidence, kept current:

| Content | Clef → file | file → Clef | Clef → Clef |
|---|---|---|---|
| Tracks, names, colours, order, folders | | | |
| MIDI parts and notes (pitch, velocity, length, channel) | | | |
| MIDI CC, pitch bend, aftertouch, program change | | | |
| Audio parts: offset, length, gain, fades, loop | | | |
| Tempo and meter maps | | | |
| Markers and locators | | | |
| Volume, pan, mute, solo | | | |
| Sends and buses, master | | | |
| Track and plugin automation | | | |
| VST3 / AU / CLAP instruments and effects with state | | | |

Each cell reads kept / changed (how) / lost. "file → Clef" uses one reference file exported by each target DAW
that the composer has.

## Commands

Registry, Actions list, Commands search, assignable keystroke (D17), live bindings in menus:
File: Import DAWproject…, File: Export DAWproject…. Both in the File menu after Import / Export entries.
Export is available with an open document; Import always.

## UI

The report is a kit dialog (title, grouped list, Copy to clipboard, Close). It needs an approved mockup before
implementation; reuse an existing kit list component.

## Out of scope

Merging a DAWproject into the open project; MCP tools; export options beyond the path; video; scenes and clip
launcher; Clef → Clef lossless round trip through DAWproject (the `.clefproject` is the native format).

## Acceptance

- Automatic: every exported `project.xml` and `metadata.xml` validates against the pinned XSD; import of the
  DAWproject repository's example files; malformed archives refused; export of a rich fixture project and re-import, asserting the coverage table's kept rows;
  flattening (articulation keyswitches/CC, transposition, chords track, sections as markers, active take only);
  report contents for each lossy kind; the open document unchanged after export (dirty flag, undo, path);
  import is untitled, audio copied into `Audio/`, missing plugin handled; commands counted.
- Coverage table filled from measurement.
- Manual, per available target DAW: a Clef export opens there with notes, tempo, markers and audio in place; a
  file exported there opens in Clef. Results recorded per DAW, untested DAWs named as untested.
- GUI: menus and the report dialog, snapshot against the approved mockup.
- CI green on the pull request.

## Evidence

[History and evidence](../Evidence/D85-DAWproject-Import-Export.md).
