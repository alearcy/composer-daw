---
name: Chip
kind: component
kit: none yet
status: app-local
source: [Source/Arrangement.cpp, Source/Mixer.cpp, Source/RackEditor.cpp (ModChip), Source/ArrangementLane.cpp, Source/MainComponent.cpp]
tokens: [field, text, accent, secondary, background]
used-in: [track-header, mixer, fx-rack, arrangement, transport-bar, window]
snapshot: pending
---

# Chip

## Purpose
A small toggle that shows or hides something attached to its owner and says how much there is.

## Anatomy
Short text in 10–11 px on a `field` chip, 20 high: "A n" (automation lanes, n = parameters with a
curve), "T n" (take lanes, two or more takes), "◆N" (pinned macro lane), "LIST" (playlist), "MAP".
Lit = `accent` text while what it opens is shown. BROWSER and the channel-strip toggle in the status
row are the same chip without fill. The modulation **~ chip** is the exception: solid `accent` with a
`background` glyph so it reads as a button.

## Metrics
Header widths: ◆N 30, A n 32, T n 30. Height 20.

## Behaviour
Each chip invokes a registry command; when its column is missing (narrow header) the overflow and
the track menu offer the same command.

## Do / Don't
- Don't use a fill to show "on" (fills belong to lamps); only the text colour changes.
- Open issue (UI10.3): each surface paints its own chips; becomes one kit `Chip`.
