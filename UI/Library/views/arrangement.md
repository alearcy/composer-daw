---
name: Arrangement
kind: view
kit: paintFolderPreview, folderPartBounds, paintGlobalHeader, trackBandHeight, SearchField, paintMatchHighlight, paintRangeOverlay, paintLiftShadow, paintNote
status: mixed
source: [Source/Arrangement.cpp, Source/ArrangementLane.cpp, Source/MarkerLanes.cpp, Source/ChordLane.cpp, Source/TempoLane.h, Source/AudioImportViews.h]
components: [note, range-overlay, shadows, chip, colour-picker, scroll-zoom-bars, search-field, menus, notice-box, callout]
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

## Audio parts (D05)
Approved boards: [Audio Editing (D05)](https://claude.ai/artifact/YAjpNzUt5aBSYYRVLAejvM). Snapshots:
`snapshots/audio-parts.png`, `audio-trim.png`, `audio-drop.png`, `audio-import-progress.png`, `audio-refused.png`,
`audio-missing-notice.png`.
- An audio part keeps the part grammar: track-colour fill, the 11-px name top left in `foregroundFor(fill)`,
  the same 1-pixel selection outline as a MIDI part. The waveform replaces the notes, in `foregroundFor(fill)`
  at 75 %, in the area under the name. From the Big height (76) upward a stereo file shows each channel in
  its own half with a faint seam (the same ink at 25 %); below that every channel draws over one area.
- **Missing file**: the track colour at 20 % with a 1-pixel outline in the track colour, no waveform, the
  `warning` glyph (11 px, `danger`), the name in `text` and " · Not found" in `danger`; from 34 px of height
  a second line "Plays silence · Relink Missing Audio…" in 10-px `secondary`.
- **Trim**: the left and right 6-pixel bands of an audio part resize it (Alt free). While the left edge drags,
  the audio being cut away shows at 22 % of the track colour with its waveform at 55 %, and a `peacock` readout
  chip (10 px, 18 high, 21 px above the part) reads "Start h:mm:ss.mmm · offset +s.sss s". Neither edge passes
  the file's start or end.
- **Drops** (Finder, Browser Audio): the target lane gets a 1.5-pixel `accent` outline; a 2-pixel `accent` bar
  marks the start from the first ghost to the last; each file is a dashed `accent` ghost (10 % fill) as long as
  its audio, captioned name · h:mm:ss.s. Files beyond the first sit on "New audio track" ghost rows (Normal
  height, `background`, a dashed `barLine` header with the audio glyph) directly below the target, or below the
  last track over empty space. With several files a `field` badge by the pointer reads "N files · bar B". Over a
  track that refuses audio there is no ghost: a `field` chip by the pointer gives the reason in `danger`, which
  the status line repeats on drop.
- **Pending import**: each file waits at its place with the track colour at 30 % and a 55 % progress fill.
  After half a second the import call-out (`ImportProgressView`, 380 wide, panel with a divider edge and an
  arrow at the first pending part, kept inside the visible timeline, above the timeline in the arrangement)
  lists each file with its state and a groove for the running one, and Cancel import (Escape).
- **Refused files** after an import: a call-out (`RefusedFilesView`) with the warning glyph, "N files were not
  imported", how many did, FILE (`danger`) and REASON (`secondary`) rows and the primary OK.
- **Missing audio on open**: the kit [notice box](../components/notice-box.md) lists FILE, PARTS and LAST
  LOCATION with Later and the primary Relink… (Return); the status row keeps the one-line form.
- An audio part's menu has Copy, Rename Part..., Duplicate, Delete and Paste only; double-click selects it and
  opens no editor.
- **Waveform zoom** (D05 refinement, board 4, `snapshots/waveform-zoom.png`, `waveform-zoom-callout.png`): one
  drawing scale, ×1 to ×16, for every audio part's waveform (the trim preview too; never a gain, never missing
  parts). Each channel area clips its waveform, so peaks past it are flattened at the edge. The `trackAudio`
  glyph fills the [scroll bars](../components/scroll-zoom-bars.md)' corner, `secondary` at ×1 and `accent`
  above; its tooltip gives the scale and the live binding of Waveform Zoom…. A click opens a
  [call-out](../components/callout.md) (`WaveformZoomView`, 112 × 236): bold "Waveform", a vertical kit
  [fader](../components/fader.md) on a log₂ scale with ×1 … ×16 marks in 9-px `secondary`, and the ×-readout
  (12 px). It follows the fader live; double-click or Option-click resets to ×1.

## Rules
Visual folders and summing-bus folders are distinct roles; never convert implicitly. Folder collapse
is view state.
