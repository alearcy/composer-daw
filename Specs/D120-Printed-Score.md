# D120 — Printed score and parts

Status: accepted by the composer 2026-12-11; closed when its merge into `main` has a green CI run. Spec and
[mockup](https://claude.ai/artifact/N7Ec7eXxirEvx6QZsDZmxf) approved 2026-12-11; the window is described in
[score-layout](../UI/Library/views/score-layout.md). Pages are engraved by Verovio ([E10](E10-Engraving-Probe.md)).
Builds on [D86](D86-Score-Lane.md) (transcription, track score settings, notation dynamics) and
[D117](D117-MusicXML-Export.md) (instruments, articulations, tempo, keys, chords).

## Goal

The composer turns the sketch into pages to hand to players and to a recording session: a conductor's score and
the single parts, without leaving Clef.

## Behaviour

### Window
**Score Layout…** (File menu) opens a window of its own: the document menu (full score or a part), page and zoom
controls, Print and Export PDF on top; instruments (include, merge, split, reorder) on the left; the white page
preview in the middle; Page, Texts and Show settings on the right. A right click on a bar adds or removes a system
or page break.

### Documents
- A **full score** and one **part** per instrument, sharing the same front matter.
- Range: the whole project or the loop range, extended to whole bars.
- By default each ticked MIDI track is one instrument. Tracks can be merged into one instrument (for example
  Violins I legato and pizzicato) and instruments reordered. Merged tracks share one staff, as voices where their
  notes overlap.
- The full score groups instrument families with brackets, in the instrument order the composer set. Parts collapse
  empty bars into multi-bar rests.
- The full score is at concert pitch by default, with a switch to transposed; parts are always transposed.
- The document never changes the notes or playback. Its settings are saved with the project.

### Layout
Automatic, steered by rules: paper size, orientation, margins, staff size, bars per system, and forced system and
page breaks. No hand-moving of symbols or texts. Paper: A4 portrait by default; A3, US Letter or Tabloid.

### Page content
- Title, subtitle, composer, arranger/orchestrator, date, copyright, cue or project name, footer, page numbers.
- Everything D117 writes: notes, voices, clefs, key and time signatures, tempo, dynamics and hairpins,
  articulations and slurs.
- Optional, each with its own switch: markers as rehearsal marks, chord symbols, film timecode with bar numbers
  over the systems.

### Output
- **Export PDF…**: one file for the score, one per part.
- **Print…** through the macOS print dialog.

### Commands
Opening the document, Export PDF and Print are in the shared registry with Actions, Commands search and assignable
keystrokes.

## Details
- **Hide empty staves** (Show tab, off by default, full score only): each system leaves out the instruments with no
  notes in it and names the rest by an abbreviation. The first system shows every instrument when they all fit the
  page. Tempo, rehearsal marks, chords and bar texts stay, on a staff that plays in their bar; where none plays, the
  top staff is kept for them.
- When a system is taller than the page, the document is engraved with a smaller staff, down to 3.6 mm, without
  changing the saved setting; the window says the size used. If that is not enough it warns that the music does not
  fit, and Export PDF counts the files with staves off the page.
- Paper, orientation, margins, staff size and bars per system are set for the full score and, separately, for all
  parts together; breaks belong to one document.
- A merged instrument takes the words its tracks' names share ("Violins I"), the first track's score settings, and
  keeps overlapping notes as voices.
- Families are read from the instrument names (English or Italian); two or more adjacent ones get a bracket.
- Without a scale on the chord lane, one key is inferred from all instruments for the whole document.
- A multiple rest keeps only the tempo: a bar with a rehearsal mark, text or dynamic stays a bar of its own.
- Rehearsal marks carry the marker's name. Chord symbols are off by default.
- **Export PDF…** asks for a folder and writes "Title - Full score.pdf" and one "Title - Instrument.pdf" for each
  ticked instrument, asking before replacing. **Print…** prints the document shown.
- The layout runs off the message thread; Export PDF lays out on it, so the window waits while it writes.

## Dependency
Verovio 6.4.1 is pinned in `cmake/fetch-dependencies.sh` and built by `cmake/Verovio.cmake` as a dynamic library:
the app bundle carries it in `Frameworks`, with its data and licences in `Resources/verovio`. It runs inside Clef,
so a fault in it closes the application. The `Engraving` and `ScorePrint` tests cover it.

## Out of scope
Editing notes on the page, hand-moving symbols, lyrics, percussion maps, several cues in one document, cue notes in
parts.

## Acceptance
1. A project with piano, a B♭ clarinet, a horn in F and strings gives a score and parts the composer would hand to
   players: no collisions or unreadable bars, judged on the printed page.
2. Title block, footer and page numbers appear as set, on the score and every part.
3. Merged tracks appear as one instrument; parts are transposed.
4. Layout rules (staff size, bars per system, forced breaks) are followed and reopen with the project.
5. Exporting and printing leave the notes unchanged; commands are in Actions and Commands search.

## Evidence
[History and evidence](../Evidence/D120-Printed-Score.md).

## Resolved points
Composer, 2026-12-11: score and parts; automatic layout with rules; subtitle/arranger/copyright texts, markers,
chords and timecode; manual track merging; PDF and print; project or loop range; concert score by default.
Approved 2026-12-11 with the merged-staff, multi-bar rest, family bracket and paper size proposals.
