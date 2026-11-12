---
name: Arrangement
kind: view
kit: paintFolderPreview, folderPartBounds, paintGlobalHeader, globalSeam, paintRangeOverlay, paintLiftShadow, paintNote
status: mixed
source: [Source/Arrangement.cpp, Source/ArrangementLane.cpp, Source/MarkerLanes.cpp, Source/ChordLane.cpp, Source/TempoLane.h]
components: [note, range-overlay, shadows, chip, colour-picker, scroll-zoom-bars]
views: [track-header, timeline-rulers, track-lanes, tool-row, chord-lane]
snapshot: snapshots/arrangement.png
---

# Arrangement

## Anatomy, top to bottom
1. [Timeline rulers](timeline-rulers.md) with the locator band.
2. **Global band**: tempo, marker, [chord](chord-lane.md) and arrangement lanes. Headers painted by `paintGlobalHeader`
   (`globalHeader`, the lane glyph, uppercase caption), lanes on `globalLane`, closed by a 2-pixel
   `globalSeam`. The arrangement track is a 24-pixel lane of rounded blocks in their colour, with a
   chain chip (welded/broken), LIST and "+" right-aligned in its header; marker headers carry "+".
3. **Pinned block**: pinned root tracks and folders, sticky under the band, ending in a 2-pixel seam.
4. Track rows ([track header](track-header.md) + timeline) with their [lanes](track-lanes.md).
5. Bottom block: buses, FX returns and master, pinned.

## Timeline
`canvas` with the project grid (`grid`, bar lines `barLine`, nothing closer than 8 pixels). Parts
keep their track colour, selected parts add the selection outline and handles. A MIDI part resizes
from a 6-pixel end band in whole beats (Alt free); a trim that would cut a note is refused with a
status message. Folder stripes carry members' parts as dimmed miniatures (45 %), one band per
member, clipped to the stripe, never editable. A Select drag from empty space draws the
[range overlay](../components/range-overlay.md). Parts lift with a shadow while dragged.

## Rules
Visual folders and summing-bus folders are distinct roles; never convert implicitly. Folder collapse
is view state.
