# D06 — Chords and composition

## Status

Specified 2026-11-12 from the composer interview; spec approved by the composer 2026-11-12;
mockup approved 2026-11-12 (after the comment round recorded in the rules marked "revised").
D06.1 implemented and accepted by the composer after a GUI check 2026-11-12. D06.2 implemented
2026-11-12, automated checks passed, composer's GUI check and listening pending. D06.3 implemented
2026-11-12 and accepted by the composer after two rounds of GUI fixes ("provato e funziona"). Done.
**Revision 2026-11-13 (composer):** CHORD TONES is retired ("ci complica un po"): rule 17, the chip,
the out-of-chord marks and *Toggle out-of-chord notes* are removed (its command ID stays reserved);
`composerRollChordTones` is no longer read and is dropped on save. Mentions below are history.
**Revision 2026-11-13 (composer, mockup https://claude.ai/artifact/5BCECRPQKTsLA6D4ZeugKa boards 5–6):**
the piano roll shows a **Scale row** above the chord band (while the project has chords or scale
changes); out-of-scale rows are a faint red tint with a 3-pixel red edge at the visible left
(option C, token `outOfScale` #C75A50) instead of the darker fill; selected notes keep their track
colour with a white outline (no oxblood fill); the arrangement's inline notes (D49) are filled white
when selected, the others in the part's ink at 60 % (composer's choice); red never means "selected" on a note. The keybed
marks are unchanged: the scale at the playhead, switching when it crosses a scale change.
Mockup (Claude Design):
https://claude.ai/artifact/QCicLZHJHyQtvGv5TrqRWb — boards 1 (chord track and scale row),
2 (chord editor callout), 3 (write chords to track, conflict prompt), 4 (piano roll: chord band,
scale rows, out-of-chord notes, chord gestures). Builds on [D45](D45-Marker-Tracks.md) (global lanes under the arrangement
ruler), [D43](D43-Meter-Track.md) (bar grid), [D90](D90-Locators.md) (ruler bands in both rulers),
[D67](D67-Automatic-Monitoring.md) (MIDI input reaching the app) and the piano roll (D02/D03).
Harmonic revision (changing a chord and having track notes follow) is out of scope; scale-constrained
quantise is D69 and global transposition D78.

## Requirement (composer interview, 2026-11-12)

### Chord track and project scale

1. **One global chord track.** A single chord lane sits with the tempo and marker rows under the
   arrangement ruler, stays there while tracks scroll, collapses and resizes like them. It holds
   harmony only: chord events with a position and a length (an event lasts until the next one or its
   own end). It has no instrument of its own.
1a. **Play via an instrument track** (revised 2026-11-12, mockup comment; replaces "no dedicated
   listening"). The lane header has a *Play via* menu listing existing instrument (MIDI) tracks, None
   by default. With a track chosen, playback sends each chord event, voiced with the last write
   settings (rules 12–13, Sustain by default), into that track's instrument path beside its own parts;
   the target's mute and solo apply and nothing is written into its parts. Clicking a chord event and
   every change in the chord editor audition the chord there while stopped. Deleting the target track
   sets *Play via* back to None. The generated MIDI is prepared off the audio thread and played as a
   sample-accurate source, like a clip; no allocation or locking in the callback.
2. **Project scale with changes on the timeline.** A scale row (key + mode: major, natural/harmonic/
   melodic minor, the church modes) belongs to the chord track. A new project has one scale event, C
   major, at bar 1; adding events models modulations. Each scale event lasts until the next. Chord
   events show their roman numeral in the scale in force (non-diatonic
   chords show no numeral; secondary-dominant numerals are out of scope).
3. **Musical anchoring.** Chord and scale events keep their bar/beat when tempo or meter changes.
4. **Gestures, as arrangement parts.** Select tool clicks/Shift-clicks, drags to move, drags an
   edge handle to lengthen or shorten the event exactly as a part is resized, on the arrangement grid
   with Alt bypassing snap; the Draw tool (pencil) drags on empty lane space to draw an event over
   that range exactly as a part is drawn (a click draws one grid length); the chord (the one played on
   a MIDI input, else the tonic) is written at once and selected, and the editor opens only when the
   composer asks (double-click, Edit chord…; revised 2026-11-12); Erase removes crossed events; double-click
   opens the chord editor. Copy, cut, paste and duplicate work on chord events. Escape cancels a gesture;
   each gesture is one undo step.
5. **Arm.** The chord track has an arm button. Armed, recording writes recognised chords (rule 9).

### Chord editor

6. **Builder editor, Cubase style.** A panel with root (12 pitches, spelled by the scale), quality
   (maj, min, dim, aug, sus2, sus4, 5), seventh/extension (6, 7, maj7, 9, 11, 13, add9, …),
   alterations (b5, #5, b9, #9, #11, b13) and bass note (slash). The name reads in jazz/pop
   notation (`Cmaj7`, `Dm7b5`, `G7(b9)/B`, `F#dim7`). A row of the diatonic chords of the scale in force
   (I … vii°, triads and sevenths) fills the editor with one click.
7. **MIDI input.** While the editor is open, a chord played on the MIDI keyboard fills it (root,
   quality, extensions, bass from the lowest note). Enter commits, Escape cancels; commit is one undo
   step.

### Recognition

8. **Live display.** A chord display (transport bar or chord-track header) always shows the name of
   the chord played on the MIDI input, and in the piano roll the name of the selected notes, else of
   the notes sounding under the playhead in the open part. Ambiguous sets show the most common name;
   fewer than two pitch classes show nothing.
9. **Insert from MIDI.** A played chord is inserted on the chord track only when the chord track is
   armed and recording (one event per chord change, quantised to the grid), or when the chord editor
   is open (rule 7). Otherwise it is display only.
10. **Chord track from a part.** A command analyses the selected part(s) or notes and writes chord
    events on the chord track over that range, one per harmonic change at grid resolution. Existing
    events in the range: ask Replace / Cancel. One undo step.

### From chords to notes

11. **Voicing belongs to the writing, not the chord.** The chord track stores harmony only; voicing is
    chosen when notes are written into a track, so the same progression can be close for strings and
    spread for a pad.
12. **Voicing controls.** Inversion (root, 1st, 2nd, 3rd), bass separate in its own octave (on/off;
    slash chords always honour their bass), spread (close, drop-2, drop-3, drop-2+4, open), doubling
    (root octave on/off), top octave. **Voice leading** (on by default) picks, for each chord, the
    voicing of the chosen shape closest to the previous chord (least total semitone movement); a
    chord can be locked to its explicit inversion, which the next chord then leads from.
13. **Rhythm.** *Sustain* (one note per chord event, its length) or a grid value (1/1, 1/2, 1/4, 1/8,
    1/16, with triplet and dotted) repeated over each event, with a gate % and a velocity.
14. **Three ways to write.**
    - **Write chords to track** command: the selected chord events (else those in the loop range)
      into the selected MIDI track, through a dialog with rules 12–13; a new part is created over the
      range when none covers it, an existing part is extended to cover it.
    - **Drag** chord events from the chord lane onto a track: drops at the pointer's grid position,
      then the same dialog.
    - **Drag into the piano roll**: chord events dragged from the chord lane onto the open piano
      roll are written on the fly at the drop's grid position (Alt free), with the last-used voicing
      and rhythm, no dialog; a ghost previews the notes while dragging.
    - **Stamp chord** (command only, no tool; revised 2026-11-12): writes the chord in force at the
      playhead into the open part, with the last-used voicing and rhythm, one event's length.
    Whenever the written range already holds notes, ask Replace / Add / Cancel. Each write is one undo
    step.

### Piano roll

15. **Chord band in the ruler** (read-only, like markers): chord names over their ranges; a click
    locates there.
16. **Scale rows and keys.** Grid rows out of the scale in force are shaded and every in-scale key
    on the keybed carries an accent mark (one toggle, on by default). A **Fold** menu button chooses
    Off, Scale (only in-scale rows) or Used notes (only the pitches the open part holds); folded rows
    close up and the keybed shows only the kept keys. Fold is view state, saved with the document.
16a. **Build a chord from a note** (revised 2026-11-12, mockup comment), no chord track needed.
    Holding Control (⌃, a setting under Keyboard › Gestures) and dragging up from a note, with the
    Select or Draw tool, stacks the next diatonic third of the scale in force above the top note at
    each step (3 → triad → 7th → 9th → 11th → 13th); dragging down removes steps. Ghost notes show
    their interval (M3, P5, M7…) and a ladder shows the chord name and numeral. ⌃⇧ steps chromatically
    by semitone with interval names. Release writes the ghosts with the source note's start, length
    and velocity, one undo step; Escape cancels. With several notes selected, each builds its own
    stack. Notes are clamped to 0–127 (the ladder stops there).
16b. **Strum.** Holding ⌃⌥ and dragging right or left on a chord (selected notes sharing a start)
    staggers their starts: right low → high (up-strum), left high → low (down-strum). The offset is
    free, never snapped, shown in ms per note; note ends stay, so later notes shorten (a note is never
    shortened below one tick). The strum is its own undo step after the chord was built: the first
    undo restores the aligned starts, the next removes the added notes. Re-strumming a strummed chord
    is a new step that replaces the previous offsets.
17. ~~**Out-of-chord notes.**~~ Retired 2026-11-13 (see Status).

### Persistence and commands

18. **Saved with the project.** Chord and scale events, lane height, collapsed and armed state, the
    last-used voicing/rhythm and the piano-roll toggles reopen with the document. Events are children
    of the edit state written through the edit's undo manager; missing state is the default, so older
    `.composer` files open unchanged and no schema bump is needed, as D42–D45.
19. **Commands** (category Chords; registry, Actions list, Commands search, assignable keystrokes,
    live bindings in menus and the lane context menu, D17): Add chord at playhead, Edit chord,
    Delete chord, Add scale change at playhead, Chord track from selection, Write chords to track,
    Stamp chord, Play chords via selected track, Stop chord playback (Play via None), Toggle chord-track arm, Toggle scale rows, Fold off / Fold to scale / Fold to used notes, Toggle out-of-chord notes, Lock chord
    inversion. Enabled only with a document; selection-based ones only with a matching selection.

## Edge cases

- A chord event with zero length is refused; chord events never overlap: a placed (added, moved,
  resized, pasted, recorded) chord wins, an earlier chord it overlaps ends where it starts, a later one
  starts where it ends, one it covers is removed.
- Before the first scale change C major is in force (the implicit change at bar 1); a change at bar 1
  replaces it.
- Scale change mid-chord: the numeral follows the scale at the chord's start.
- Write chords to a track that is not a MIDI track, or with no track selected: refused with a status
  message.
- Voice leading across a gap (no chord between two events) still leads from the previous chord.
- Recognition with sustain pedal: held notes count; notes released before the change do not.
- Notes above 127 or below 0 after voicing are moved by octaves into range.

## Phases

- **D06.1** Chord and scale model, chord-name parser/printer, recognition (pure, unit-tested); chord
  lane, editor, scale row, Played display, MIDI input in the editor and armed recording.
- **D06.2** Voicing and voice leading (pure, unit-tested); Write chords to track, drags to a track and
  to the piano roll, Stamp chord, the conflict prompt; Play via (rule 1a) and the editor's audition,
  which voice with the write settings.
- **D06.3** Piano-roll chord band, scale rows and keys, Fold, out-of-chord notes, the Selection
  readout (rule 8's piano-roll half), build and strum from a note (16a, 16b); Chord track from a part.

## Acceptance

- Unit: name round trips (`Cmaj7`, `Dm7b5`, `G7(b9)/B`, `F#dim7`, `Bbsus4`, `C6/9`), recognition of
  every quality in root and inverted positions, diatonic chords and numerals for each mode, voicing
  shapes (drop-2 of `Cmaj7` = G3 C4 E4 B4 from top B4), voice leading `C → F → G → C` moving ≤ 2
  semitones per voice in close position, rhythm subdivision and gate, conflict Replace/Add, range
  clamping.
- Save/reopen keeps chords, scales, lane state and settings; undo restores each gesture and write.
- GUI by hand (composer): draw a progression, edit with the builder and from the MIDI keyboard, record
  chords on the armed track, write to a strings track with voice leading, drag a chord into the piano roll, build and strum a chord with the modifiers, see
  the chord band, scale rows and out-of-chord notes. Listening is the composer's evidence.

## D06.1 — implementation (2026-11-12)

### Design decisions

- **Pure model** `Source/ChordMap.h` (`composer::chord`): `Chord` (root, quality, extension, a
  `majorSeventh` flag, up to two alterations, slash bass), `Scale` (key, nine modes), `Event`,
  `ScaleEvent`; tones, jazz/pop names, a parser that matches against the builder's own table (so every
  name it prints parses back), recognition, diatonic triads/sevenths, numerals, `place` (the
  no-overlap rule) and `Recorder` (armed recording's change detection).
- **Names.** A thirteenth omits the eleventh. `b5`/`#5` follow an extension directly (`m7b5`,
  `7#5`), every other alteration is bracketed (`7(b9)`, `7(#9,b13)`); minor-major is `m(maj7)`. A
  tone of the scale takes its degree's letter (G# in A harmonic minor, E# in F# major); other pitch
  classes follow the key signature, C major using C# Eb F# Ab Bb.
- **Recognition** picks the exact match with the lowest complexity (triads, then sevenths, then
  added tones and alterations; a slash bass costs more; m7b5 counts as a seventh chord, so D F Ab C
  is Dm7b5, not Fm6/D). Partial voicings (no fifth, rootless) name nothing.
- **Numerals** need every tone, the slash bass included, inside the scale; minor and diminished
  numerals are lower case, `°`, `ø7`, `°7`, `+` as usual. Secondary dominants are out of scope.
- **Storage.** `COMPOSERCHORDS` on the edit state holds `CHORD` and `SCALE` items written through the
  edit's undo manager; a change rewrites the lane's chords in one transaction. Missing state is an
  empty lane in C major, so no schema bump. Every field read from a file is clamped; items with no
  id, a non-finite or empty range are skipped. Lane height, collapsed and armed are view state saved
  on the edit root.
- **MIDI input.** `ChordInput` (`Source/ChordInput.h`) listens to every physical MIDI input with
  atomic counters only (no allocation, no lock on the MIDI thread); held keys and keys held by the
  sustain pedal count. The message thread reads them for the Played display (15 Hz), the editor's
  fill (20 Hz) and recording (the UI timer, 30 Hz). Devices are attached in `syncLiveInputFeedback`
  and forgotten when they vanish, never touched again.
- **Armed recording.** With the lane armed and no MIDI track armed, Record plays the transport and
  records only chords (`isRecording()` is true for that take; Stop or a transport that stopped by
  itself commits it as "Record chords"). With a MIDI track armed both record, and the chords join the
  take's "Record MIDI" undo step. Each change is snapped to the arrangement grid at the 30 Hz poll,
  so a change lands within one poll (about 33 ms) before snapping; a loop pass that wraps ends at the
  loop end and later passes win. The count-in is not heard.
- **Editor.** Builder rows are rows of lit text buttons, not segmented controls (6–12 choices; the
  library's segmented control stops at four). The approved mockup's extension row had `maj7` as a
  segment; it is a separate toggle so `maj9`, `maj13` and `m(maj7)` can be built. A drawn chord
  is written at once and the editor opens only on request (composer, 2026-11-12); in the editor
  Cancel or a click outside writes nothing. A new chord starts as the chord
  played on a MIDI input, else the tonic triad of the scale in force.
- **Shown on demand** (composer's choice, 2026-11-12): like the arrangement track (D53), a new
  document hides the lane; *Show chord track* (registry, Edit menu, ruler menu with a tick, lane
  header menu) toggles it, and Add chord / Add scale change at playhead and Arm show it. Shown is view
  state saved with the document.
- **Commands** (category Chords): Show chord track, Add chord at playhead, Edit chord…, Delete chord,
  Add scale change at playhead, Arm chord track, Collapse chord track; Copy, Cut, Paste, Duplicate and Delete act on the
  chord lane while it has focus (`CommandContext::chords`). Edit menu: Add chord at playhead, Add scale
  change at playhead, Arm chord track. New kit glyph `Icon::chord`.

### Verification (2026-11-12)

- `ChordTests` (pure model): passed — round trips of every name in the acceptance list and more,
  recognition of every quality in root position and inversions, diatonic chords and numerals in C
  major, A harmonic minor and every mode on D, `place`, `scaleAt`, `Recorder`.
- `ProjectSessionTests --chords`: passed — session add/trim/move/remove with undo, scale changes,
  save/reopen with view state, damaged-file clamping, lane gestures (draw + editor OK/Cancel, move,
  edge resize, Escape, trim on overlap, erase, scale row add/drag), clipboard, registry commands.
- Style kit tests: passed with the new glyph.
- `ctest` in `build-tracktion-matched`: 13/13 passed. The full `ProjectSession` run takes about 59 s, so
  its ctest timeout went from 60 to 90 s; the registry count is now 393 and the Edit menu lists the
  four chord rows.
- Real-component snapshots `UI/Library/snapshots/chord-lane.png` and `chord-editor.png`
  (`ProjectSessionTests --library-snapshots`) match boards 1 and 2. Differences, by design: the
  separate maj7 toggle; G7(b9)/B shows no numeral in C major (Ab is outside the scale; the mockup's
  "V7(b9)" was in A harmonic minor); the header's second line names the scale at the playhead (Play
  via arrives with D06.2).
- GUI pass in the built app (assistant, computer use, 2026-11-12): Add chord at playhead shows the
  lane with C / I; the Draw tool drag draws a ghost over bars 3–5 and opens the editor; Dm + 9 + OK
  writes Dm9 / ii9 selected; the end edge lengthens it; moving it over C replaces C and one Cmd+Z
  restores both; a double-click on the scale row adds a change and its menu sets C harmonic minor;
  the arm turns red and a chord-only take records and stops cleanly; Hide Chord Track hides the lane
  and Edit › Show chord track brings it back with its content.
- Composer GUI check (2026-11-12): "provato e funziona" — D06.1 accepted.
- Fix after acceptance (composer, 2026-11-12): drawing a chord (and Add Chord Here) no longer opens
  the editor; the chord is written at once and edited on request.
- Fix after acceptance (composer, 2026-11-12): a chord's context menu *Add Scale Change Here* starts
  the change at that chord's start, not at the pointer; on empty lane space it stays at the pointer.

## D06.2 — implementation (2026-11-12)

### Design decisions

- **Pure model** `Source/ChordVoicing.h` (`composer::chord`): `WriteSettings` (inversion, spread, top
  note, voice leading, separate bass and its octave, double root, rhythm value, feel, gate,
  velocity), `upperVoices`, `withBass`, `movement`, `voiceProgression`, `render`, `written`
  (Replace / Add). C4 = 60.
- **Voicing.** The chord's tones are stacked from the root, inverted, spread, then moved by octaves
  until the top voice is the highest at or below the **top note** (the dialog's "Top note at or below",
  C5 by default; rule 12's "top octave"). The top voice never drops, so the ceiling holds for every
  spread: drop-2 and drop-3 lower the second or third voice from the top, drop-2+4 both, **open**
  lowers every second voice from the top (the same as drop-2+4 on four voices, wider on five or
  more). A triad has no drop-3; a power chord has nothing to drop. A ninth or thirteenth keeps its
  tones above the octave in root position.
- **Bass.** A slash chord always has its bass directly under the voices; *Separate bass* puts the
  bass (the root without a slash) in the chosen octave (C2 = 36), lowered when that octave would sit
  inside the voices. *Double root* adds the root under the lowest voice.
- **Voice leading** compares only the upper voices: every inversion at the top note and one octave
  below, least total movement, ties broken by the smallest single move (so `C F G C` never moves a
  voice more than a tone). Equal-size voicings pair voice by voice; otherwise each note goes to its
  nearest neighbour. A single chord (a stamp, one dragged chord) takes the explicit inversion.
- **Lock** is the one voicing fact stored on a chord (`locked`, written only when set): the chord
  takes the explicit inversion of the write settings. The lane shows "· locked" beside the numeral.
- **Rhythm.** Beats are quarter notes: 1/1 = 4 beats; triplet × 2/3, dotted × 1.5. The gate is a
  share of each step; the last step ends with the event.
- **Write** (`ProjectSession::writeChords`): one transaction "Write chords to track". The target is
  the given part (Stamp, piano-roll drop), else the track's first part touching the range, extended
  on either side with its notes kept in place (D37 growth), else a new part "Chords" over the range,
  which becomes the selected part. A note is *in the range* when it starts inside it; the conflict
  counts every MIDI part of the track, and Replace removes those notes from all of them.
- **Conflict prompt.** The kit alert with Replace (default), Add, Cancel, for the command, both drops
  and the stamp. With no notes in the range the write happens at once.
- **Settings** are stored with the document when Write is pressed (`composerChord…` properties on
  the edit root, like the lane's view state; clamped on read, no schema bump). Cancel stores nothing.
  They are not undoable.
- **Dialog** (`Source/ChordWriteDialog.h`): a non-modal dialog window. Spread and rhythm value are
  rows of lit buttons (five and six choices), inversion and feel are segmented controls; gate and
  velocity are stepper fields. Differences from board 3, by design: the lit button rows instead of
  one segmented row (the library's limit of four); the top note menu lists every pitch from C3 to
  B7 in octave submenus.
- **Drags.** Moving chords more than 10 px below the lane starts a drag that carries their ids
  (`composerChords:1,2`); the lane itself is left as it was. The arrangement shows the dashed ghost
  over MIDI tracks only and opens the dialog on the drop; the piano roll shows ghost notes voiced
  with the last settings and writes on the drop. In the piano roll the first chord lands on the
  pointer's grid position (Alt free) and the others keep their spacing.
- **Ghost over a track under the chord** (composer, 2026-11-12; replaces rule 14's "drops at the
  pointer's grid position" for the drag onto a track). The drag carries how far into the earliest
  chord the pointer grabbed it (`composerChords:1,2@offset`), so the ghost starts at the pointer
  minus that offset, snapped to the grid (Alt free): dragged straight down it coincides with the
  chord's own segment, and moving sideways shifts it by the same amount.
- **Stamp chord** writes the whole event in force at the playhead (its start to its end) into the
  open part.
- **Play via** (rule 1a). `ProjectSession::refreshChordPlayback` voices the whole lane with the
  write settings on the message thread and publishes an immutable snapshot for the target track
  (`Source/ChordPlayback.h`); `ComposerChordPlaybackNode` (`Source/ChordPlaybackNode.h`, spliced into
  the generated Tracktion builder between the clip MIDI and the D31 chase node) turns it into note
  ons and offs positioned inside the block from the block's beat range. It runs for every audio
  track and does nothing without a snapshot. Audio thread: one hazard-pointer acquire, a binary
  search, no allocation (output storage is reserved in `prepareToPlay`), no lock; at most 512 note
  ons per block, note offs never dropped. A locate, a play start or a republished snapshot releases
  what is held and starts the chord already sounding; stop and Play via None release everything.
  What the node holds lives per track, not per graph, so a rebuilt graph still releases it. The
  notes carry their own source id, so the D21 gate keeps them apart from a part's same pitch; the
  gate, the track's mute/solo and its latency apply because the node is upstream of them.
  The lock-free handoff of D31 moved into `Source/SnapshotHandoff.h` as a template shared by both.
- **Play via target.** Stored as the track's id; a target that no longer exists (or is not an
  instrument track) reads as None and is saved as None. Undoing the deletion brings the link back
  with the track.
- **Audition.** Pressing a chord on the lane and every change made in the chord editor sound the
  chord through the Play via track while the transport is stopped (live injection, as the keybed
  audition), released after the press or about 0.7 s. A chord played on the MIDI input fills the
  editor without an audition (the player already hears it). With Play via None nothing sounds.
- **Commands** (category Chords): Write chords to track…, Stamp chord, Play chords via selected
  track, Stop chord playback (Play via None), Lock chord inversion; no default keystrokes. Edit
  menu: Write chords to track…, Stamp chord. Lane menus: Write Chords to Track…, Lock Inversion (with
  a tick), and on the header the two Play via commands.

### Verification (2026-11-12)

- `ChordTests` (pure): passed — the shapes (`Cmaj7` drop-2 from top B4 = G3 C4 E4 B4, drop-3,
  drop-2+4, open), inversions, `C F G C` led with no voice moving more than two semitones, a locked
  chord, bass and doubling, range clamping, settings clamping, rhythm steps and gate, Replace / Add,
  the playback node's block logic (start, end on a block boundary, repeated pitch, locate, stop,
  None) and the snapshot handoff.
- `ProjectSessionTests --chords`: passed — write to a new part, undo/redo, Add and Replace, a grid
  rhythm, extending a part, a write into a given part, refusals (bus track, no track, no chords),
  lock, settings and Play via through save/reopen, damaged settings clamped, Play via publishing on
  lane edits, settings and undo, nothing written into the target's parts, a deleted target; the
  dialog from the registry, its controls, Write, the conflict prompt answered Add, the lock and Play
  via commands, a drop on a track (dialog at the grid position), a drop into the piano roll (ghost,
  then the write) and Stamp chord.
- `TransportTests` (`D06.2 chord Play via render PASS`): the real track graph stepped at 44.1 kHz /
  256 — each chord starts and ends on its beat to the sample, the old chord is released before the
  new one at a change, a locate inside a chord starts it, stop releases it (the D21 gate releases
  its own copy too, so a release may arrive twice), a muted target plays nothing, a lane edit is
  picked up without rebuilding the graph, Play via None releases what sounds.
- `ctest` in `build-tracktion-matched`, serial: 13/13 passed (registry count 398). The full
  `ProjectSession` run failed about one time in three on the D06.1 check "A click draws one grid
  length": the check waited a fixed 30 ms for the editor's call-out to close. It now waits until
  the call-out is gone (`ChordChecks::settle`); six full runs in a row passed afterwards.
- Real-component snapshots `UI/Library/snapshots/chord-write-dialog.png` and `chord-lane.png`
  (`ProjectSessionTests --library-snapshots`) compared with boards 3 and 1; differences as listed
  under Dialog.
- Built app (assistant, background computer use, menus and dialog windows only; clicks did not reach
  the main window in the background): Edit › Write chords to track… opens the dialog ("Creates a part
  over bar 1"); Drop-2 and 1/4 light, the feel and gate enable and the preview follows; Write writes;
  the second dialog remembers the settings and reads "Writes into “Chords”, bar 1"; Write shows
  "Track 2 already has notes there — 12 notes in “Chords”…" and Replace completes.
- NOT VERIFIED: gestures in the main window of the built app (Play via menu, drag to a track and
  into the piano roll with their ghosts, the lane's audition), listening through an instrument, and
  real timing on an audio device. These are the composer's GUI check and listening.
- Fix after the composer's GUI check (2026-11-12): the ghost over a track was drawn from the pointer
  to the right; it now keeps the grab offset. `ProjectSessionTests --chords` passed with the new
  check (a chord grabbed 2.5 beats in and dragged straight down drops on its own beats 20–24).
- Composer GUI check of the ghost fix (2026-11-12): "provato e funziona".

## D06.3 — implementation (2026-11-12)

### Design decisions

- **Pure model** `Source/ChordNotes.h` (`composer::chord`): `analyse` (chord track from notes),
  `nextStackTone` / `stackTones` / `stepsReaching` (build), `intervalName`, `stepName`,
  `strumStarts`, `Fold` and `foldedPitches`, `outOfChord`.
- **Chord track from a part** (rule 10). The cells are the grid lines at the zoom of the view the
  selection comes from (the piano roll's for selected notes, else the arrangement's for the selected
  parts), starting on the grid line at or before the first note. A cell's chord is recognised from
  every note sounding in it; a cell that names no chord but whose tones all belong to the chord before
  it (a melody note over held harmony) extends that chord; any other cell leaves a gap; equal
  neighbours merge. `ProjectSession::replaceChords` clears the range (a chord reaching into it is
  cut back, one inside it removed) and writes the chords in one step "Chord track from selection".
  With chords already in the range the kit alert asks Replace / Cancel; the lane is shown.
- **Build** (rule 16a). Each step adds the tone two scale degrees above the top note (above a tone
  outside the scale, the lowest scale tone at least a minor third up); ⇧ steps by semitone. The
  step count is how many stack tones lie at or below the pointer's pitch, so a ghost appears as the
  pointer reaches its row; a diatonic stack stops at the thirteenth, any stack at 127. A ghost that
  repeats an existing note (same pitch and start) is skipped. Release writes the ghosts in one step
  "Build chord" and keeps source and new notes selected, so a strum can follow. The pressed note
  must belong to the active part (a note of another open part makes it active first).
- **Strum** (rule 16b). The chord is the selection when the pressed note is in it (two or more
  notes), else the active part's notes starting with the pressed note. The drag's width spreads over
  the notes (the last note starts under the pointer), so the offset per note is the width over
  n − 1, never snapped; the status bar reads "Up-strum: N ms per note" at the tempo there. Starts are
  measured from the chord's earliest start, so a re-strum replaces the previous offsets. One step
  "Strum chord".
- **Modifier** (rule 16a's setting). Settings › Editing › *Chord gestures*: ⌃ Control (default) or
  ⌘ Command, an application setting. The spec said "Keyboard › Gestures"; the Keyboard shortcuts
  page is JUCE's key-mapping editor, which holds no other settings, so the row lives in Editing and
  its search keywords include "keyboard gestures". On macOS a Control-click is also a popup-menu
  click: the canvas checks the chord gesture first.
- **Fold** (rule 16). Scale keeps the tones of every scale in force over the open parts' range and
  also every pitch that holds a note: a fold never hides a note (edge case decided here). Used notes
  with no note shows every row. Rows are rebuilt on refresh, never during a gesture; a note dragged
  onto a folded-away pitch draws on the nearest shown row until the rows are rebuilt; moves step by
  shown rows. The pitch at the top of the view stays there when rows open or close.
- **Scale rows**. The shade follows the scale changes along the time axis; the keybed marks show
  the scale at the playhead.
- **Out-of-chord** notes are judged at their start against the chord in force (slash bass counts);
  selected notes keep the selection colour unmarked.
- **Chord band** (rule 15): 16 px under the marker row, present while the project has chords, the
  chord name spelled by the scale at its start and its numeral. A click locates to the chord's start.
- **Selection readout** (rule 8's piano-roll half): the selected notes, else the active part's notes
  sounding at the playhead. It updates on selection, playhead and edits.
- **View state** (rule 18): `composerRollFold`, `composerRollScaleRows`, `composerRollChordTones` on
  the edit root, clamped on read; missing state is the default, so no schema bump.
- **Tool row**. The readout, Fold, SCALE and CHORD TONES sit right-aligned before the fits. The row was
  already full at common widths; on a short row they yield in reverse priority (readout first, Fold
  last). By the layout arithmetic: at 1900 px with the channel strip open all four show; at 1512 px
  only Fold with the strip open, Fold, SCALE and CHORD TONES with it closed.
  The commands stay in the registry, Commands search and their keystrokes.
- **Kit**: `paintPitchRows` over a row list and `paintKeyRows` (the folded keybed, one key per row:
  a piano cannot fold), `paintScaleMark`, token `outOfScale` (#0A1214).
- **Commands** (category Chords): Chord track from selection, Toggle scale rows, Fold off, Fold to
  scale, Fold to used notes, Toggle out-of-chord notes; no default keystrokes. The Fold menu lists the
  three fold commands with their live bindings.

### Verification (2026-11-12)

- `ChordTests` (pure): passed — the analysis (C under a melody note, F, G7 ending where no chord is
  heard, a slash bass, one pitch class), stacked thirds in C major and A harmonic minor, above a tone
  outside the scale, chromatic, the 127 ceiling, pointer steps, interval and ladder names, up- and
  down-strum with the one-tick floor and a re-strum from the anchor, the three folds, out-of-chord.
- `ProjectSessionTests --chords`: passed — the notes of a part, Replace over Am and G with its
  undo, refusals, the roll view through save/reopen and a damaged fold value; with the real
  `MainComponent`: the six commands in the registry, the tool-row controls, the readout (selection,
  then playhead), Fold to scale (75 rows, a note outside the scale keeps its row), used notes, off,
  both toggles and their chips, the chord band's layout and click-to-locate, build (triad, seventh,
  ⇧ chromatic, release as one "Build chord" step with the source's length and velocity, Escape),
  up- and down-strum as "Strum chord" steps and their undo order, two notes building their own
  stacks, the Command setting, and Chord track from selection with its Replace prompt answered Cancel.
- Style kit tests: passed with `paintPitchRows` over a row list, `paintKeyRows`, `paintScaleMark`
  and the `outOfScale` token.
- `ctest` in `build-tracktion-matched`: 13/13 passed. Two older checks followed the new defaults: the
  C# row of a C-major roll is now `outOfScale`, and the keybed audition samples turn the scale marks
  off (the mark covers the sampled pixel). Registry count 404.
- Real-component snapshots `UI/Library/snapshots/piano-roll-harmony.png`, `piano-roll-build.png` and
  `piano-roll-fold.png` compared with board 4: chord band names and numerals, out-of-scale rows, the
  E4/F#4 pair against G7 outlined, the readout "Dm9 · ii9", Fold and the chips, the ladder with
  "7th · Cmaj7 · Imaj7" lit, the folded scale keybed. Differences, by design: the readout well is
  narrower; the build ghosts are outlines without fill as drawn, but the ladder is opaque over the grid;
  the folded keybed is one key per row; recognition names a full seven-tone stack ambiguously
  ("13th · Am11(b13)/C"), a limit of D06.1's recognition, not of the build.
- NOT VERIFIED: the gestures in the built app's main window (⌃-drag and ⌃⌥-drag, including that a
  Control-click reaches the canvas and opens no context menu), the tool row at real window widths,
  and the composer's GUI check of the band, rows and marks.

### Fixes after the composer's GUI check (2026-11-12)

1. **Hearing the input.** While the chord editor is open or a chord take records, the Play via
   track (else the selected MIDI track) monitors the MIDI input as a D67 Auto condition
   (`ProjectSession::chordListeningTrack`); a track set to Off, or the Manual mode, stays silent.
   Replaces D06.2's "fills the editor without an audition (the player already hears it)".
2. **A take shows as it records.** `recordingChordLane` gives the lane with the chords heard so far,
   the one still sounding drawn up to the playhead; the lane redraws at its 15 Hz timer.
3. **Drag from the piano-roll chord band** onto the grid writes the chord as notes (last settings,
   no dialog); a click still locates. Drops into the roll keep the grab offset, from the lane too.
4. **Fold** moved beside the ruler's bars row, by the keys (composer's choice of three placements).
5. **Build and strum** work with every tool but Erase and Scissors (Draw and Paint included).
6. **SCALE and CHORD TONES** follow the tool buttons past a divider; the readout stays at the right.

Verification: `ProjectSessionTests --chords` passed with checks for 1, 2, 3 (the drop offset), 4, 5
and 6; `ctest` 13/13 passed; snapshots regenerated. NOT VERIFIED: the drag gesture itself from the
band and hearing a real keyboard in the editor and during a take.

### Second round after the composer's GUI check (2026-11-12)

1. **Chords inside Draw and Paint strokes.** While a Draw or Paint stroke is under way, holding the
   modifier shapes a chord on the stroke's note(s): ⌃ dragged up stacks steps on the drawn root (⇧ by
   semitone), ⌃⌥ dragged sideways strums it (the offset measured from where ⌥ was pressed, spread
   over the stacked notes). Letting go: Draw lengthens the chord again, Paint goes on painting and
   every new cell repeats the chord, its root on the pitch the stroke had where the modifier was let
   go (moving the pointer up or down from there moves the roots). A modified press on empty grid with
   Draw or Paint starts the stroke (it is not a context-menu click). The stroke is one step, "Draw
   chord" or "Paint chords". A modified press on an existing note still builds on that note.
2. **SCALE and CHORD TONES** are 28 px high like Legato (64 and 108 wide).

Verification: `ProjectSessionTests --chords` passed with a drawn, stacked and strummed chord (C6 E6
G6 at 0.1 beat per note, one "Draw chord" step) and a painted stroke repeating C7 E7 G7 per cell
("Paint chords"), plus the chip heights; `ctest` 13/13 passed; snapshots regenerated.

### Acceptance (2026-11-12)

Composer's GUI check: "provato e funziona" — D06.3 accepted, D06 done. Last fix in the same round:
every bodied control of both tool rows is `metrics::controlHeight` (24) tall, centred in the 28-pixel
row (the arrangement's note-length menu went from 22 to 24, the piano roll's row and the Mixer
sections menu from 28 to 24); the piano roll's Shape menu sits before the divider and the two chips.
`ctest` 13/13 passed; snapshots regenerated.
