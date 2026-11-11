---
name: Colour picker
kind: component
kit: none yet
status: app-local
source: [Source/Arrangement.cpp (Arrangement::ColourChooser)]
tokens: [panel, field, text]
used-in: [track-header, arrangement, track-lanes, fx-rack, mixer]
snapshot: pending
---

# Colour picker

## Purpose
The one way to choose any colour: tracks, folders, markers, arrangement blocks, automation lanes,
articulation rows.

## Behaviour
OK commits once (one undo step); Cancel or Escape discards. The context menu of a coloured item
offers "Use track colour" (or the owner's default) to clear its own colour.

## Do / Don't
- Never a fixed swatch list or a second picker.
- Open issue (UI10.3): lives inside `Arrangement.cpp` but serves five surfaces; moves to the kit.
