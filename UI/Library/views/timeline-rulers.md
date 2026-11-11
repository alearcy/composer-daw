---
name: Timeline rulers
kind: view
kit: paintRollRuler, rollGridLevels
status: mixed
source: [Source/TimelineRows.h, Source/LocatorBand.h, Source/Arrangement.cpp, Source/PianoRoll.cpp]
snapshot: snapshots/timeline-rulers.png
---

# Timeline rulers

Shared by the arrangement and the piano roll.

- **Timeline rows** (D44), fixed order: Bars, Timecode, Time, Samples. The first row keeps the
  ruler height (24); each further row adds 16 with 11-px `secondary` labels. Row names sit
  right-aligned in the column left of the ruler. Labels thin out with zoom; every row locates on
  click; its context menu is the registry's ticked row list.
- **Locator band** (D90): three 10-pixel rows, Loop, Punch, Project, with 9-px `secondary` names.
  Loop `accent`, Punch `danger`: 60 % while their toggle is on, 25 % off, 2-pixel edges. Project is a
  faint `secondary` span with 2-pixel `text` grips (`secondary` when following content). Drag empty
  space to draw, the body to move, within 5 pixels of an edge to resize; snap, Alt free, Escape
  cancels. The band never scrubs.
- Grid tiers are suppressed, not aliased: bars always; beats above 7 px per beat; subdivision above
  7 px per subdivision (`minimumGridPixels`).
