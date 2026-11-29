# D90 — Locators: loop, punch in/out, project start/end

## Status

Specified 2026-10-30 from the composer interview; implemented 2026-10-30, awaiting composer acceptance. Builds on [D04](D04-Transport.md)
(transport), [D15](D15-MIDI-Recording.md) (MIDI recording), [D44](D44-Timeline-Rows.md) (ruler rows)
and [D45](D45-Marker-Tracks.md) (Set loop to marker range).

## Requirement (composer interview, 2026-10-30)

1. **Three ranges, set by hand.** Loop (start/end), punch (in/out) and project (start/end). Loop and
   punch are independent, so a loop can be wider than the punch zone.
2. **Loop: manual with an automatic fallback.** While no loop locators are set, the loop follows the
   selected part, otherwise the whole arrangement, as today. Once set, the loop is the locator range
   and selecting a part no longer changes it. **Clear loop** removes the locators and restores the
   automatic loop. *Set loop to marker range* (D45) now sets the loop locators.
3. **Gestures, in both rulers (arrangement and piano roll).**
   - Drag in a band of the ruler draws the loop or punch range; dragging an edge resizes it, dragging
     its body moves it. The grid snap applies; Alt bypasses it. Escape cancels the drag.
   - Commands set a range from the selection (parts or notes: earliest start to latest end).
   - Commands set the start or end of each range at the playhead.
   - Project start and end are grips in the ruler, dragged the same way.
4. **Punch.** A punch toggle in the transport bar, beside loop and metronome, with an assignable
   keystroke. With punch on, MIDI recording captures only between punch in and punch out; notes
   that are already there merge as in D15 (replacing them belongs to D66). Record starts the playback from
   the playhead; there is no pre-roll. With loop and punch both on, every pass records the punch
   zone and merges.
5. **Project start/end.** Back-to-start goes to the project start. Playback stops at the project
   end unless the loop is on; recording never stops there. The project end bounds the render (D80).
   By default the start is bar 1 and the end follows the end of the last part; dragging the end
   fixes it, and **End follows content** restores the automatic end. While it is automatic, a
   recording past the end extends it with the new part.
6. **Anchoring.** Every locator is musical: it keeps its bar/beat when the tempo or meter changes.
7. **Undo and persistence.** Setting, moving or clearing any locator is one undo step, marks the
   document modified, and is saved in `.composer`. The loop and punch on/off toggles stay view state,
   as the loop toggle already is.

## Commands

All through the registry, the Actions list, Commands search, with assignable keystrokes and live
bindings in the menus and the ruler context menu (D17): Set loop from selection, Set loop start at
playhead, Set loop end at playhead, Clear loop, Toggle punch, Set punch from selection, Set punch in
at playhead, Set punch out at playhead, Clear punch, Set project start at playhead, Set project end at
playhead, End follows content. Enabled only when a document is open; "from selection" ones only with
a selection; "at playhead" ones are refused when the result would have zero or negative length.

## Edge cases

- A range is never empty: a drag or command that would make end ≤ start is refused with a status
  message, and the range keeps its previous value.
- Punch on with no punch range set: the record command is refused with a status message that says
  to set the range first.
- The playhead already past punch out when Record is pressed: nothing is captured until a loop pass
  brings it back into the zone, or it is stopped.
- Loop locators set beyond the project end are allowed; the loop wins over stop at end.
- D34/D37 loop-follow (a loop covering the whole part follows a resize) applies only to the
  automatic loop; manual locators never move on their own.

## Design notes

- **Punch is a post-filter, not a second armed range.** Tracktion keeps one loop range
  (`TransportControl::loopPoint1/2`) and `Edit::recordingPunchInOut` punches on that same range, so
  separate punch locators cannot use it. `record()` remembers the notes and parts the track holds;
  `stop()` commits the take, then `applyPunch` removes the new notes that start outside the range,
  cuts the ones held past punch out, and trims a part the take created to the punch zone (or removes it
  when empty). This runs inside the take's own transaction, so one undo removes the whole take.
  Monitoring stays on for the whole take; the recording preview already hides what the punch drops.
- **Locators are edit-root properties** (`composerLoopStart/End`, `composerPunchIn/Out`,
  `composerProjectStart/End`) written through the edit's undo manager, in beats and converted to time
  when applied (`applyLoopRange`), so tempo edits keep them musical. A missing property is the default,
  so older files open unchanged and no `.composer` schema bump is needed, like D42–D45.
- `setLoopToMarkerRange` (D45) now writes the loop locators; the remembered marker is gone.
- **Stop at the project end** is polled by the UI timer (`stopAtProjectEnd`, 30 Hz): only a
  playback that started before the end, never a recording or a loop. It stops, then locates on the end.
- **Ruler band.** `Source/Locators.h` holds the pure range arithmetic (grip hit test, drag);
  `Source/LocatorBand.h` the gesture, commit and painting both rulers share. The band sits at the
  bottom of each ruler so the timeline rows keep their positions; `UI/DESIGN.md` describes it.
- **Punch glyph.** `style::Icon::punch` (a take dot between in/out brackets), accent like loop.

## Commands added

Twelve registry entries in category Locators (IDs appended after `moveMarkerTrackDown`), no default
keys: in Commands search, Edit > Locators and the Locators section of both rulers' menus (punch
ticked). Go to project start and the second Stop press now go to the project start.

## Acceptance

- Unit: range validation, from-selection extents, beat anchoring across a tempo change, automatic
  vs manual loop resolution, automatic project end.
- Integration: punch-limited MIDI capture (inside kept, outside dropped, merge preserved), loop and
  punch passes, stop at project end in playback but not while recording, back-to-start to project
  start, undo/redo and save/reopen of every locator.
- GUI: ruler drags and grips in both rulers, the punch glyph and keystrokes, the context menu,
  recorded separately from the automated tests. Listening/hardware: a punch take on a real MIDI input.

## Later decisions

Decisions taken during feedback. Where they differ from the text above, they win.

- A punched part's notes stay at their absolute position, and a note ending at the part end is accepted on open.

## Evidence

[History and evidence](../Evidence/D90-Locators.md).
