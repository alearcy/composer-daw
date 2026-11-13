---
name: Arrangement
kind: view
kit: paintFolderPreview, folderPartBounds, paintGlobalHeader, trackBandHeight, SearchField, paintMatchHighlight, paintRangeOverlay, paintLiftShadow, paintNote
status: mixed
source: [Source/Arrangement.cpp, Source/ArrangementLane.cpp, Source/MarkerLanes.cpp, Source/ChordLane.cpp, Source/TempoLane.h]
components: [note, range-overlay, shadows, chip, colour-picker, scroll-zoom-bars, search-field, menus]
views: [track-header, timeline-rulers, track-lanes, tool-row, chord-lane]
snapshot: snapshots/arrangement.png
---

# Arrangement

## Anatomy, top to bottom
1. [Timeline rulers](timeline-rulers.md) with the locator band.
2. **Global band**: tempo, marker, [chord](chord-lane.md) and arrangement lanes. Headers painted by `paintGlobalHeader`
   (`globalHeader`, the lane glyph, uppercase caption), lanes on `globalLane`. The arrangement track is a 24-pixel lane of rounded blocks in their colour, with a
   chain chip (welded/broken), LIST and "+" right-aligned in its header; marker headers carry "+".
2a. **Track band** (D101; a 1-pixel `divider` line at its top closes the global band, replacing the old 2-pixel seam; the track column's vertical divider skips the band): `trackBandHeight` (36) of `background`, sticky. In the
   header column the [search field](../components/search-field.md) ("Find track", ⌘F right-aligned; its edge on the
   column's edge), then a flat `plus` glyph in `create` orange (never confused with a lane's "+"), in the
   global lanes' "+" column, that opens the Tracks menu's creation commands (New MIDI, New Audio, FX, Bus, separator,
   Add Multiple Tracks…) with live bindings (`trackCreationMenu::build`, shared with the D100
   empty-space menu). While filtering, "N of M tracks · Esc clears" sits in
   `secondary` beside it, and an empty result reads "No tracks match "…"". Enclosing folders show open.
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
