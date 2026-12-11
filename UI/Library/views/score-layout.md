---
name: Score Layout
kind: view
source: [Source/ScoreLayoutWindow.cpp, Source/ScoreEngraver.cpp]
snapshot: snapshots/score-layout.png
---

# Score Layout

D120. A resizable window of its own (native title bar, "Score Layout — project"), opened by **Score Layout…** (File
menu). Further snapshots: `snapshots/score-layout-part.png` (a part, Texts), `snapshots/score-layout-show.png`.

- **Top bar** (40 px, `panel`): DOCUMENT combo (Full score, then one part per instrument); centred page back and
  forward with "Page n of m", zoom out and in with the percentage (100 % is one point per pixel) and **Fit page**;
  **Print…** and **Export PDF…** on the right. "Laying out…", results, "Staff reduced to n mm to fit" and "Does not fit: use larger paper or fewer instruments"
  read in `secondary` before them.
- **Instruments** (264 px): section heading, family captions, one 24-px row per instrument with include checkbox,
  name and staff ("C", "B♭", "grand staff", "bass"); a merged one reads "2 tracks" and lists them below. The selected
  row is `field`; Command or Shift adds to the selection. **Merge**, **Split**, ▲, ▼; a row also drags to reorder.
- **Page preview** on `canvas`: white paper, black ink, exactly what the PDF holds. A right click on a bar opens a
  menu headed "Bar n": Start a new system here, Start a new page here, Remove break.
- **Settings** (300 px): segmented Page / Texts / Show. Page: paper, orientation, margins, staff size (stepped
  values), bars per system (Auto or Fixed), the document's breaks as removable buttons. Texts: title, subtitle,
  composer, arranger, date, cue, copyright, footer, Page numbers, Date on the first page. Show: markers, chords,
  timecode, Hide empty staves, score pitch, range.
- Keys: arrows and Page Up/Down turn pages; Command-W or Escape closes.

The printed page is not part of the dark kit: Times for texts, the engraver's own music font, title block on the first
page, running head on the following ones, footer and page number at the bottom.
