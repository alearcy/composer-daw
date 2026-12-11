---
name: Score lane
kind: view
kit: colours scoreStaff, scoreBar, scoreSelected; Dialog
status: app-local
source: [Source/PianoRollScore.h, Source/PianoRollDynamics.h, Source/ScoreLayout.cpp, Source/PianoRoll*]
components: [dialog, menus, text-button, segmented-control]
views: [piano-roll, controller-lanes, articulation-band]
snapshot: snapshots/score-lane.png
---

# Score lane (D86)

The last lane of the MIDI editor's stack: the open parts written as notation on the roll's own time axis. Hidden
until shown. Code: `Source/PianoRollScore.h`, drawn from `Source/ScoreLayout` with the Bravura font.

Mockup: https://claude.ai/artifact/EYLyY5XGusMrDGNun4KReb. Differences: the settings are the kit dialog; the clef,
key and meter sit in the header column.

From the top, all in the lane:

- **Toolbar** (28 px): collapse chevron, Concert / Transposed, the Clean–Faithful slider and Advanced… (both act on
  the active part's track), a "Display only" caption when it fits, Apply written timing to MIDI, close. Collapsed,
  only this row remains.
  The header column holds only the chevron and "Score"; the other controls start on the time area, and the playhead
  is not drawn over the toolbar.
- **Staves**, one per track (two for a grand staff), scrolling vertically. The header column holds the track name,
  the clef kind and the clef, key and meter in force, so they never cover a note. Directions from the articulation
  lanes are italic text over the staff; dynamics sit under it (between the staves of a grand staff).

Colours: `scoreStaff`, `scoreBar`, `scoreSelected` in the kit; a sounding note is the accent. Staff space 8 px. The
top edge resizes the lane (80–800 px); the notes keep at least a third of the editor.

The track settings are the kit dialog: smallest value, tuplets, short notes, overlaps, clef, hand split,
transposition; Done, Reset to defaults, Cancel.

## Dynamics lane

A lane of its own in the stack (`Source/PianoRollDynamics.h`, 40 px, snapshot `snapshots/score-dynamics.png`), above
the score and usable without it: **Show/hide dynamics lane** or "Dynamics (notation)" in "+ Add lane". The lane header
reads "Dynamics / notation", with the collapse chevron and close. The active part's marks and hairpins are chips; the
one pressed last is outlined in the accent. Draw click opens the ppp…fff menu with Crescendo and Diminuendo (one bar
long), Draw drag writes a crescendo, Select drags a chip (a hairpin's right edge resizes it), Erase or the context
menu deletes. The pointer is the armed tool (Draw, Paint, Erase).
