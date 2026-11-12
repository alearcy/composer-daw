---
name: Note
kind: component
kit: composer::style::paintNote, NoteState
status: kit
tokens: [oxblood, danger, text]
used-in: [piano-roll, arrangement]
snapshot: snapshots/kit-gallery.png
---

# Note

## Purpose
A MIDI note in the roll, and inline in arrangement parts.

## Anatomy
A rounded (2-pixel) rectangle in the track colour with an optional label (`foregroundFor`). The label starts
3 pixels past the resize-handle width on every note, so the primary note's handle never overlaps it
and the label does not shift when selection changes.

## States
| State | Rendering |
| --- | --- |
| normal | Track colour |
| hovered | Fill lift only |
| selected | Oxblood selection fill, foreground outline |
| primary | Selected plus a 3-pixel resize handle at each end (one note only) |
| muted | 35 % fill, dimmed label |
| recordingPreview | Transient oxblood fill with a `danger` outline, replaced by committed notes |
| ghost | 30 % fill, faint track-colour outline (proposed note under the pointer) |

Extras: outside the chord in force at its start (D06.3, CHORD TONES on), a 45 % fill with a
1.5-pixel solid `danger` outline (never a new fill colour; selected notes keep the selection);
outside its track's first Range Guard, a 1.5-pixel dashed `danger` edge; erase target, a
solid `danger` edge; notes of non-active parts at 70 %; ghost parts at 22 % with no label, never
hit-tested; take notes the comp doesn't play at 35 %.

## Behaviour
Lifts with a [lift shadow](shadows.md) while dragged. Identity, selection and quantization stay in
the application.
