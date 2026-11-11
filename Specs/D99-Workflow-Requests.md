# D99 — Count-in, follow playhead, plugin windows, chrome and takes requests

## Status

DONE 2026-11-11. Requested 2026-11-11 (items 10–16 of the user's list). Interview 2026-11-11: follow playhead means the views scroll
with the playhead; the count-in is one or two bars of click alone. The other items were specified in the request.
No mockup: each surface reuses an existing control (the record-mode chip, the transport glyph button, settings rows,
menu items). Extends [D30](D30-Metronome.md), [D66](D66-MIDI-Takes.md), [D96](D96-Settings-Window.md),
[D98](D98-Startup-Chooser.md) and [F05](F05-Native-Menu-Bar.md).

## Requirement

10. **Count-in.** A chip after the metronome glyph reads COUNT (off), 1 BAR or 2 BARS (lit). Its menu: Off, 1 bar,
    2 bars, and "Also on Play (not only Record)". Record always counts in when it is on; Play only when "Also on Play"
    is ticked. During the count-in only the click is heard (tracks and MIDI outputs are silent) even with the
    metronome off; the music starts at the playhead. Stop during the count-in leaves the playhead at the start.
    Machine settings. Bars follow the first meter (Tracktion's count-in).
11. **Follow playhead.** Settings › General "Follow playhead" (default on): during playback, recording and after a
    locate, the arrangement and the open piano roll scroll by a page when the playhead leaves the visible range.
12. **Open plugin on load.** Settings › General "Open plugin on load" (default on): a loaded instrument, insert effect,
    rack plugin or Monitor FX plugin opens its window at once. A multi-track instrument load opens only the last one.
13. **Commands button.** A magnifying-glass glyph just before MONITOR FX (macOS); elsewhere at the right of the
    menu row.
14. **Show Take Lanes** is always listed in the track context menu and the header menu of a MIDI track, disabled
    below two takes, followed by **New Take**.
15. **File menu.** New, Open, Open Recent, Save, Save as, **Close** (⌘W), Import/Export MIDI. Close asks to save
    changes, then shows the startup chooser on an empty session.
16. **New take without recording.** "Takes: New take" adds an empty take to the selected parts of the selected track
    (all its MIDI parts when none is selected). The new take plays over the whole part, earlier material stays as
    the previous takes, take lanes open, one undo step. Notes drawn in the part go to the new take.

Every action is in the command registry (Actions, Commands search, assignable keys): Close, Takes: New take,
Count-in: Off / 1 bar / 2 bars / also on Play, Follow playhead, Open plugin window on load.

## Design decisions

- The count-in silence is a gate node on each output device's mix in the live playback graph, before Tracktion
  sums the click (`Source/CountInGateNode.h`, patched in by `cmake/TracktionMidiSafety.cmake`). It reads one atomic
  start time; no allocation, lock or I/O on the audio thread, and renders never build it. It opens later by the
  graph latency, since the device hears the timeline that late.
- Record uses Tracktion's own count-in (`SettingID::countInMode`, including the loop roll-in); Play positions the
  transport the count-in earlier and sets the click range after starting.

## Real-time review (2026-11-11)

- Audio thread: the gate reads one `std::atomic<double>` (relaxed; a stale value lasts at most a block), copies
  its input, clears a prefix of the block and rebuilds its MIDI into preallocated storage without the note-ons
  before the start (controllers, programs and bends still reach an external device). Once a block reaches the
  start it disarms itself (compare-exchange), so loop passes and relocations are never gated. No lock,
  I/O, model access or GUI work. Renders never build the node, so bounces and exports are untouched.
- Ownership: only the message thread writes the start time: Play and Record arm it (or open it when they have no
  count-in, so a transport that stopped by itself cannot leave it armed), Stop and a failed start open it, Seek
  goes through Stop. Graph rebuilds and device changes keep it valid: it is a value, not a pointer into a graph.
- Timing: the gate opens at the start plus the graph latency, as the device hears the timeline that late; a
  looped Record rolls in before the loop start, where the gate is closed, and every pass after is at or past it.
- Sample accuracy: the gate opens on the sample where the start falls (ceil), and the click is outside it.

Independent review (subagent, 2026-11-11) found: `removeIf` could reallocate on the audio thread, an armed gate
cut the latency-length start of every loop pass, and external MIDI lost controllers in the count-in. All three are
fixed as described above. A second review of the fixes confirmed them and found the Record gate armed at the
playhead instead of the loop start when looping (a pre-roll blip); it is now armed where Tracktion starts the take.
Also: the gate fades in over 5 ms at the start, preview edits are never gated, and a low-latency buffer restart
during a count-in keeps its clicks. A third review of the final code found no defects (loop range and punch
cases checked against Tracktion's performRecord). The render test also covers loop Record with the playhead
outside the loop; the hosted test player cannot reproduce the pre-roll race, so that fix rests on review. The user listened in the app and heard the click alone before the start (2026-11-11).

## Limits

- No Play count-in while the loop is on (Tracktion jumps a looped Play into the loop).
- A note that starts inside the count-in and sustains past the start is heard from the start on (it fades in over 5 ms).

## Acceptance

- Builds; the existing suites pass with the moved Commands button and the renamed File items.
- `Tests/TransportTests.cpp` (checkCountInAudio) renders the live graph through the hosted device: without a
  count-in a note in bar 1 sounds; with one bar on Play each count-in beat clicks (metronome off), the gaps between
  the clicks are silent although a note plays there, the music sounds from the start, Stop in the count-in returns
  to the start, and a Record-only count-in leaves Play alone. Record from beat 4 clicks each beat of the bar
  before it, is silent between the clicks, and plays the material from the start.
- In the app (2026-11-11, driven by hand): the chip, Play from bar 9 counting in from bar 8, Stop in the count-in,
  follow playhead paging, plugin windows on load (insert and Monitor FX), Settings › General, the Commands glyph,
  the track menu, File › Close; New take on a part with two drawn notes: Take 1 keeps them (not in the comp), the
  part and editor are empty, a drawn note lands in Take 2, two undos restore the part.
- Listening: the user heard the click alone before the start (2026-11-11), and again on the final build in Play,
  Record and loop Record with the playhead outside the loop: click only, the music enters cleanly.
- Accepted by the user 2026-11-11.
