---
name: Chord lane
kind: view
kit: paintGlobalHeader, drawIcon (Icon::chord, Icon::record), LookAndFeel button painting
status: app-local
source: [Source/ChordLane.cpp, Source/ChordEditor.h]
components: [callout, text-button, menus, icons]
views: [arrangement]
snapshot: snapshots/chord-lane.png
---

# Chord lane

## Purpose
D06: the one global Chords lane in the arrangement's global band, under the marker lanes and above
the arrangement track. It holds harmony only (chord events and scale changes) and makes no sound.
Mockup: https://claude.ai/artifact/QCicLZHJHyQtvGv5TrqRWb, board 1 (lane) and board 2 (editor).

## Anatomy
- **Header** (`paintGlobalHeader`, `Icon::chord`, caption "CHORDS"): chevron (collapse), the
  **Played** display (a `canvas` well, the chord on any MIDI input in bold 12 px `accent`, caption
  "Played" in 10 px `secondary`), and the arm glyph (`Icon::record`, `danger` when armed,
  `secondary` otherwise). A second 10 px `secondary` line names the scale at the playhead.
- **Scale row**: 15 px at the top of the lane. Each change is a 2-pixel `accent` edge and its scale
  name in 9 px `secondary`; with no change, "C major" from bar 1. Hidden while collapsed.
- **Chord row**: one rounded (2 px) event per chord on `field`; name bold 12 px `text`, numeral
  10 px `secondary` below when the lane is at least 26 px tall inside. Selected: `selection`
  (oxblood) fill, 1-pixel `text` outline and 3-pixel `text` edge handles. While drawing, the range is a
  50 % `field` ghost with an `accent` outline. Erase marks crossed chords with a
  1.5-pixel `danger` outline. Bar lines `grid`; the playhead crosses the lane.

## Metrics
Default height 56, 40–160 by its lower edge, 20 collapsed (`chord::defaultHeight`, `minimumHeight`,
`maximumHeight`, `collapsedHeight`). Edge grab 4 px.

## Behaviour
- Gestures as parts: Draw drags on empty space to draw a chord (a click draws one grid step); it is
  written at once (the chord played on a MIDI input, else the tonic) and selected. The editor opens
  only when asked: a double-click or Edit Chord…. Select clicks (Shift adds), drags to move,
  drags an edge to lengthen or shorten; Alt bypasses snap; Escape cancels; Erase removes what it
  crosses. A placed chord trims the chords it covers (no overlaps). Each gesture is one undo step.
- Scale row: double-click (or a Draw click) adds a change carrying the scale in force; drag moves it;
  right-click or double-click a change for Key, Mode, Delete.
- Context menus are projections of the registry: Edit Chord…, Copy, Cut, Duplicate, Delete Chord,
  Add Scale Change Here (at the chord's start, not the pointer); on empty space Add Chord Here, Add Scale Change Here, Paste; on the header
  Arm, Collapse, Add Chord / Scale Change at Playhead.
- Arm: with the lane armed and no MIDI track armed, Record plays the transport and records only
  chords; with a MIDI track armed both record and the chords join the take's undo step.

## Chord editor (callout content)
Snapshot: `snapshots/chord-editor.png`. A [callout](../components/callout.md) anchored to the chord: bold 16 px title, "Scale: …" right;
a `canvas` preview well with the name (26 px), numeral and tones (12 px `secondary`), the MIDI lamp
(`accent` while a key is held on any input) and a two-octave keybed picture (`cap` / `background`
keys, lit tones `accent`). Then rows of lit [text buttons](../components/text-button.md) (lit =
`peacock`, kit `buttonOnColourId`): ROOT (12), QUALITY (maj, min, dim, aug, sus2, sus4, 5),
EXTENSION (—, 6, 7, 9, 11, 13, add9, 6/9) with a separate **maj7** toggle, ALTERATIONS (b5, #5, b9, #9,
#11, b13; at most two), BASS (a menu button: Root or a pitch). Two rows of diatonic buttons (triads,
sevenths) with name and numeral. Cancel and the primary OK at the bottom right. Return commits,
Escape or a click outside cancels. A chord played on any MIDI input fills the editor.

## Do / Don't
- Do keep harmony on the lane and voicing in the write-to-track dialog (D06.2).
- Don't add a free-text name field: the name is printed from the builder.
- The builder rows are rows of lit buttons, not segmented controls: they hold 6–12 choices, where the
  segmented control stops at four (resolved against the approved mockup, which drew them as one row).
