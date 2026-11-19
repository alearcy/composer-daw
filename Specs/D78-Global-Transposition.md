# D78 — Global transposition track

## Status

DONE 2026-11-19 — automated checks and renders pass; GUI use and listening accepted by the composer ("funziona
tutto"; the revised piano-roll row: "ora la vedo, chiudi D78"). Interview 2026-11-19. Spec APPROVED by the composer 2026-11-19 ("Approvo"), with the recommendation of each
open point. Implemented 2026-11-19: automated checks and renders pass; the composer's GUI check and listening are
pending (acceptance open). GUI check 2026-11-19: the composer accepted everything ("funziona tutto") except the
piano-roll badge, replaced the same day by the roll's Transpose row (rule 10, revised); that row awaits the
composer's check. Mockup (Claude Design, APPROVED by the composer 2026-11-19, "Approvo"): https://claude.ai/artifact/1E6vnsSkj4u4Nx4Y7vYGik —
board 1 the arrangement (Transpose lane under Chords, sounding chord names and scale row, an audio part shifting,
an excluded track), board 2 the event callout (value slider) and the event and lane menus, board 3 the piano
roll's *Sounds* badge over written pitches (superseded by rule 10's revision), board 4 the track menu entry and Commands search.
Builds on [D06](D06-Chords.md) (global chord lane, project scale, roman numerals, *Play via*),
[D45](D45-Marker-Tracks.md) (global lanes under the arrangement ruler), [D43](D43-Meter-Track.md) (bar grid),
[D75](D75-Audio-Stretch-Algorithms.md) (stretch mode per part, prepared rendering, preparing bar),
[D67](D67-Automatic-Monitoring.md) (live MIDI input), [D11](D11-Track-Context-Menu.md) (track menu) and
[D17](D17-Commands-And-Keybindings.md) (commands).

## Interview (2026-11-19)

- **Model**: a non-destructive transposition lane. Events carry a semitone offset over time and apply at
  playback; written notes, chords and audio files never change.
- **Scope**: MIDI parts, audio parts (pitch shift, length unchanged), chords and scale (shown at their sounding
  key), with a per-track exclusion.
- **Scale link**: independent. The offset is separate from the written scale; the sounding scale is the written
  scale plus the offset.
- **Range**: −12…+12 semitones.
- **Boundaries**: the start decides for a note; audio changes pitch exactly at the boundary, mid-part.
- **Piano roll**: written pitches, with a badge naming the offset (revised: an optional Transpose row, rule 10).
- **Live input**: monitored transposed; recorded as written (played pitch minus the offset), so it plays back as
  it was heard.
- **Default exclusion**: tracks with a drum map start excluded — see open point 1.

## Goal

Hear a cue a minor third higher for a singer or a different orchestral colour, or modulate the last chorus, with
one change on the timeline, without rewriting every part and without losing the written version.

## Rules

### Transposition lane

1. **One global lane**, *Transpose*, with the tempo, marker and chord rows under the arrangement ruler: it stays
   while tracks scroll, collapses and resizes like them, and is hidden until the composer shows it (the global
   lanes menu, as D45).
2. **Events.** Each event has a bar/beat position and an offset in semitones (−12…+12, 0 allowed); it lasts until
   the next event. Before the first event the offset is 0. Events keep their bar/beat when tempo or meter change.
3. **Display.** Each event reads `+3` / `−2` / `0` and, beside it, the sounding key of the scale in force there
   (`+3 · E♭ major`). A non-zero range is tinted so a transposed passage reads at a glance.
4. **Gestures, as chord events.** Select tool clicks, Shift-clicks, drags to move on the arrangement grid (Alt
   bypasses snap); the Draw tool clicks on the lane to add an event at the grid position with the offset of the
   event before it; Erase removes crossed events; double-click (or *Edit transposition…*) opens a value slider
   (−12…+12) on the event. Copy, cut, paste and duplicate work on events. Escape cancels; each gesture is one
   undo step.

### What follows

5. **MIDI parts.** Each note sounds at its written pitch plus the offset in force at its start (a note crossing a
   boundary keeps its start's offset). Sounding pitches outside 0–127 are not played (no octave folding); the
   lane header warns `N notes out of range` for the visible range. Chase and note-offs use the same sounding
   pitch so no note hangs when an event moves under a held note.
6. **Audio parts.** An audio part follows the offset curve: its pitch changes exactly at each boundary, its
   length and timing do not. The shift is prepared off the audio thread with the part's stretch mode (D75), the
   part keeps playing at its previous pitch until the new rendering is ready, and the D71/D75 preparing bar shows
   progress. A Tape part — open point 2.
7. **Chords and scale.** Chord names and the scale rows on the chord track show the sounding chord and key; the
   roman numerals do not change (they are relative). *Play via* (D06 rule 1a) and chord audition play the
   sounding chord. Writing chords to a track (D06 rule 14) writes the written chord, so the written notes
   transpose like every other part.
8. **Per-track exclusion.** Every MIDI and audio track has *Follow global transposition* (on by default) in the
   track menu and the track drawer; an excluded track plays as written and its header shows a small crossed
   transposition mark while any event is non-zero. A folder track's setting applies to its children.
9. **Live MIDI input.** A monitored track that follows plays input at the offset in force at the playhead;
   recording writes the played pitch minus that offset, so playback matches what was heard. A note that would
   be written outside 0–127 is dropped and counted in the status message after recording.

### Piano roll

10. **Written pitches.** Notes, the keybed and the scale rows stay at the written pitch and the written scale
    (so in-scale tinting matches the notes). Auditioning a note (click, keybed) plays it at its sounding pitch.
    **Revised 2026-11-19 (composer, after the GUI check: "anziché mettere quel badge sulla toolbar … abilita la
    lane in modo che possa scegliere di vederla appena sopra quella dell'articulations"):** no badge; an optional,
    read-only **Transpose row** directly above the articulation band shows the offset and sounding key from each
    change ("+3 · Eb major", "Plays as written" on an excluded track). *Show transposition row in piano roll*
    (Commands, the ruler menu) toggles it; shown by default while the project has a transposition (composer: "non
    vedo lane" when it started hidden), saved with the document.

### Persistence and commands

11. **Saved with the project.** Events, the lane's height, collapsed and shown state, and each track's *Follow*
    flag are children of the edit state written through the edit's undo manager. Missing state is the default
    (no events, every track follows), so older `.composer` files open unchanged and no schema bump is needed.
12. **Commands** (registry, Actions list, Commands search, user-assignable, no default key): *Show/hide
    transposition lane*; *Add transposition event at playhead*; *Edit transposition…*; *Transpose up a
    semitone* / *Transpose down a semitone* (the selected events, else the event in force at the playhead,
    creating one at bar 1 when none exists); *Reset transposition* (removes every event, asks first);
    *Toggle follow global transposition* (selected tracks). Available only where they apply; menus and tooltips
    show live bindings.

## Out of scope

Octave folding of out-of-range notes; a transposition per track (that is the D59 Transpose node); rewriting
written notes to the sounding pitch ("consolidate"); formant control; key-change detection from audio.

## Open points (recommendations first)

1. **Drum maps do not exist yet.** No drum-map concept is in the code or specs, so the interview default
   ("drum-map tracks start excluded") cannot apply. Recommendation: every track follows by default; when drum
   maps land, their tracks start excluded.
2. **Tape parts** cannot shift pitch without changing length. Recommendation: a Tape part shifts pitch with
   Polyphonic for the transposition only, keeping Tape for its own stretch; the part badge shows both.
3. **Piano-roll scale rows.** The interview answer also mentioned showing the scale and keybed transposed; with
   notes at written pitch that would mismatch the in-scale tint, so rule 10 keeps them written and the badge (now the roll's Transpose row)
   names the sounding key. Recommendation: keep rule 10.

## Acceptance

- Automated: offset lookup (before the first event, at and across boundaries, bar/beat anchoring after tempo and
  meter changes); MIDI sounding pitch by note start, 0–127 drop and count, no hanging note when an event moves
  under a held note; per-track exclusion and folder inheritance; live input recorded at written pitch; chord
  names and scale rows at sounding key with unchanged numerals; persistence round trip and older files
  unchanged; each gesture and command one undo step; registry, Actions list and Commands search entries.
- Render: a sine audio part shifted +3 measures the expected frequency with unchanged length and onset; a change
  mid-part switches pitch at the boundary sample within the mode's latency.
- GUI (composer): lane gestures, the roll's Transpose row, exclusion mark, preparing bar on an audio part, compared with the
  approved mockup.
- Listening (composer): a mixed MIDI + audio cue transposed, and a mid-cue modulation.

## Implementation (2026-11-19)

- Model `Source/Transposition.h` (events, `offsetAt`, sounding scale and chord, the audio pitch curve, the
  playback snapshot, `HeldNotes` and `apply`); session `Source/ProjectSessionTransposition.cpp` (events in
  `COMPOSERTRANSPOSE` on the edit state, Follow as `composerTransposeExcluded` on a track or folder definition,
  `refreshTransposition` publishes per track through `handoff::Registry` with `refreshChordPlayback`, `pitchCurveOf`,
  the take written at played − offset).
- Playback: `ComposerTranspositionNode` (`Source/TranspositionNode.h`), inserted by `cmake/TracktionMidiSafety.cmake`
  after the Play via node and before the chase node, gate and plugins, so parts, Play via chords, auditions and live
  input all pass it; the node never allocates or locks; held notes keep the pitch they started at across graph
  rebuilds.
- Audio: `audioQuantise::Plan::pitch` (copy seconds → semitones) joins the plan and the copy's name; the renderer cuts
  each block at a change and sets Signalsmith's transposition; Tape plays its speed as pitch plus the offset; attack
  splices are dropped where the offset is not 0. A part plays its untransposed copy until the new one is ready (D75).
- UI: `Source/TransposeLane.*` (lane, call-out, menus), the roll's Transpose row (`PianoRoll.cpp`), the chord lane's sounding names,
  the header mark, the track and folder menus, the strip's checkbox, commands in `MainCommands.cpp`.

### Limits

- A locate (or play start) inside a note that crosses a change re-sends the note at the offset where playback starts,
  as Tracktion re-sends it there; from its own start it plays at its start's offset.
- A looped audio part plays at the offset of its start throughout; an ARA part does not follow (its plugin owns the
  audio). Step input writes the keys pressed (not played − offset).

### Evidence (2026-11-19)

- `ProjectSessionTests --transposition` (ctest `TranspositionSession`): pass — model (offset lookup, sounding scale and
  chord, `HeldNotes` by source, drops outside 0–127), session (add/replace/move/remove/reset/nudge, each one undo step,
  ±12 clamp, tempo change keeps bar and beat, Follow on tracks and folders, the published snapshots, notes out of
  range by range, a take written at played − offset with one note dropped and counted, save/reopen of events, Follow
  and view state, damaged values, older files), the chord lane's sounding names and scale row with unchanged
  numerals, the lane's gestures (Draw, drag one undo step, double-click call-out, copy/paste, Erase, collapse), the
  ten registry commands (descriptions, no default keys), the track menu's ticked entry and the roll's Transpose row
  (toggled from the registry, grid pushed down by its height, saved with the document).
- `TransportTests --transposition` (ctest `TranspositionPlayback`): pass — through the track graph a note keeps its
  start's offset to its note off (60 across the change at beat 2 on and off as 60), +3 and −2 sound to the sample
  (offs within Tracktion's usual 4 samples), 126 + 3 neither starts nor stops, a held note released at its started
  pitch after its event changed, an excluded track plays as written, a reset reaches the running graph, nothing written
  changes. Renderer: +3 on a 440 Hz tone 525.0 Hz (zero-crossing estimate; 523.3 expected, within 1 %) in Polyphonic,
  Rhythmic and Light at the same length; a change at 1 s 438.5 Hz then 524.2 Hz; Tape 200 % +3 261.4 Hz (261.6
  expected) at twice the length; through the session an audio part +3 525.0 Hz ending at 2.0 s, and 440 Hz when its
  track is excluded.
- Full `ctest` in `build-tracktion-matched`: 48/48 passed (CommandChecks' registry count 510 and the Edit menu's
  documented list updated).
- Real-component snapshots `UI/Library/snapshots/transpose-lane.png`, `transpose-editor.png`, `piano-roll-transpose.png` (the revised
  row)
  compared with boards 1–2: as drawn, except sounding keys spelled "Eb" (the chord lane's existing spelling, not "E♭")
  and the mockup's explanatory footer lines, which are not UI. The header mark and track menu (boards 1, 4) are
  covered by the session checks, not by a snapshot.
- GUI and listening: accepted by the composer 2026-11-19 (everything at the first check except the badge, then the
  revised Transpose row).
