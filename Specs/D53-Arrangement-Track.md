# D53 — Arrangement track with blocks welded or loose to content

Status: CLOSED 2026-10-30 — user acceptance: "perfetto chiudi task". Extends [D45](D45-Marker-Tracks.md) (sticky header lanes) and [D34](D34-Part-Resize.md) (parts).

## Interview (2026-10-30)

- A lane under the markers holds named, coloured song-form blocks (start/end in beats), drawn and resized in place; saved, undoable.
- Weld is one global switch (default welded). Welded: move/copy carry the parts inside the block, parts crossing an edge are split there; delete removes the content and closes the gap; insert opens space. Only parts and blocks move — tempo, meter and markers stay. Loose: blocks move alone.
- Playlist: block ids in an alternative order (repeats allowed), played without touching the timeline; **Flatten** writes it into the timeline in one undo step.

## Acceptance

- Lane gestures: drag empty space to draw (grid snap, Cmd bypasses), drag to move, Alt-drag to copy, edges to resize (content never follows a resize), double-click to rename, Delete to delete, right-click for colour, duplicate, insert, add to playlist. Header chips: WELD/LOOSE and LIST (playlist menu: append, remove last, clear, play, flatten).
- Blocks never overlap; invalid ranges, blank names, inserts inside a block and missing playlist entries are refused without mutation.
- Eleven registry actions (Commands, assignable keys, Edit menu): show lane, add/insert at playhead (four bars of the meter map), weld toggle, rename, duplicate, delete, add to playlist, clear, play playlist, flatten (confirmed).
- Every operation is one undo step; blocks, weld, playlist and lane visibility survive save/reopen.

- Revision 2026-10-30 (user review): the lane is added from the ruler's right-click menu ("Arrangement" section: show lane ticked, add block), like a marker track; block colours use the shared colour picker.

## Implementation

- `Source/ArrangementTrack.h` (`composerArrangement/BLOCK`, `loose`, `shown`, `playlist`); `Source/ArrangementTrack.cpp` holds the session operations: `splitClipsAt` (Tracktion `splitClip`), `clipsWithin`, `shiftContentFrom`, `copyClip` (state copy with remapped ids), block CRUD, move/copy/delete/insert/duplicate, playlist, follower and flatten. Clips on every part-holding channel move; routing channels and the master are untouched.
- `Source/ArrangementLane.*`: the lane component in the timeline's sticky header.
- Playlist playback: **Play** locates to the first entry and starts the transport; each block-end jump is posted to the engine with Tracktion's `EditPlaybackContext::postPosition(jumpTo, whenToJump)`, so it is sample-accurate. A 5 ms message-thread timer advances the entry, posts the next jump, resynchronises after a locate and stops after the last entry (`shortcut:` that final stop can land up to one audio buffer late). An explicit Stop, or a transport stop lasting ~100 ms, ends playlist playback; the project-end auto-stop is suspended meanwhile.

## Revision 2026-10-30 (user review, second pass)

- Interview: global lanes must stand apart from tracks → a **global band** with icons; the playlist lives in a **panel docked right** (channel-strip width) with a full editor; **Play** starts from the first entry and stops after the last.
- Global band: tempo, marker and arrangement headers use the kit's recessed `globalHeader` surface with an icon (metronome, flag, blocks) and an uppercase caption (`style::paintGlobalHeader`); their lanes use `globalLane`; a 2-pixel seam (`style::globalSeam`) closes the band above the first track. Kit 1.6.0: tokens, `tokens.json`, the Impeccable sidecar and `UI/DESIGN.md` updated together.
- `Source/PlaylistPanel.*`: entries with index, block colour, name and length in bars; drag to reorder, Delete to remove, "+ Add block", or drag a block out of the lane onto the panel (`MainComponent` is the `DragAndDropContainer`); Play/Stop and Flatten; the playing entry is outlined. **Show playlist panel** (View menu, Commands, LIST chip) toggles it; view state, not saved. The playlist menu on the LIST chip is gone.
- Fix: "Play playlist" only armed a follower and never started the transport.
- Evidence (2026-10-30): `TransportTests::checkPlaylistPlayback` plays B A B with real Tracktion playback — every entry in order, stop after the last, worst overrun 0.005 beat (was 0.12–0.17 beat with message-thread locates), explicit Stop ends it. `ArrangementStateChecks::playlistPanel` — command toggles and docks the panel, insert, drag reorder (one undo), Delete, length in bars; render `d53-playlist-panel.png` inspected. Style kit 1/1 (new tokens and icons), full ctest 5/5, app launched. Not verified: gestures by hand, playlist seams by ear.

## Revision 2026-10-30 (user review, third pass)

- Interview: after Flatten the blocks are **removed**; only the linear song with the repeated parts remains, and the status bar reports what was written.
- The armed tool's pointer shows over the arrangement lane; global headers lightened (`globalHeader` #131E21, kit 1.6.1).
- Block rename is inline over the block: Enter commits, Escape cancels, Tab/Shift-Tab commit and move to the next/previous block (the timeline scrolls to it).
- A right-aligned "+" on the arrangement and marker lane headers adds a block / a marker at the playhead; the ruler menu no longer offers "Add arrangement block" or "Add marker at playhead".
- The weld switch is a chain glyph (`Icon::chain` / `Icon::chainBroken`); LIST is lit while the playlist panel is open; the panel has a close (×) button.
- Evidence: `ArrangementStateChecks` — inline rename with Tab/Escape and one undo step, flatten without blocks, LIST lit/unlit, + adds a block at the playhead, ruler menu without the add entries, close button; render inspected; style kit 1/1 (new glyphs), full ctest 5/5, app launched. The marker "+" reuses the tested `addAtPlayhead` and was not driven by a check.

## Revision 2026-10-30 (user review, fourth pass)

- The "+" (and **Add arrangement block**) appends a four-bar block right after the last block (bar 1 on an empty lane), never at the playhead. **Insert arrangement block** still works at the playhead.
- Marker lines now cross the pinned bus/FX/master footer as well (D45 fix).
- Evidence: `ArrangementStateChecks` — "+" with the playhead inside a block appends 16 beats after the last block; a red marker line is sampled in the master row (the check fails with the fix removed). Full ctest 5/5.

## Evidence

- Automated (2026-10-30): `ArrangementStateChecks::arrangementBlocks` — overlap/name validation, welded move with edge splits, loose move, welded copy, ripple delete and insert, insert-inside refusal, duplicate, playlist validation, save/reopen, flatten of `Verse Verse Chorus` with content and trailing parts, one-step undo for each; lane placement, hit testing and hide/show. Render `d53-arrangement-track.png`, inspected. Full ctest 5/5.
- Native GUI: the app launched and ran; lane gestures, menus and dialogs were not driven by hand.
- Not verified: playlist playback timing and seams by ear (no audio session); listening/hardware.
- Limits: welded move/copy onto existing parts layers the content (no overwrite); Flatten removes parts lying between blocks inside the arranged region (confirmed, undoable).
