# D109 — Dual channel strip

Status: done; automated checks and manual acceptance pass. Spec and mockup approved 2026-11-30.

Extends [D25 Track Inspector](D25-Track-Inspector.md), whose strip behaviour stays unchanged unless
stated here.

Mockup (Claude Design, approved 2026-11-30): https://claude.ai/artifact/MYusqMeeByToUCuBPGRSbx

## Goal

See and edit the selected channel and the channel it feeds side by side, as in Logic.

## Behaviour

- The left drawer keeps its width (`inspectorWidth`, 208). The existing inspector command hides it.
- **Header** (full width, selected channel only): name with arm and monitor, and the TRACK block
  (Record, Transpose, Delay, Chain and PDC wait, Lanes). The destination has no TRACK block.
- Under the header, **two narrow strips** side by side, built like the mixer's strips: input, trim,
  inserts, sends, automation, pan and width, fader with meter and dB, M / S, output, name box.
  There is no control to hide the right one. Narrow rows differ from D25: column sections have no
  written headings, slots show the plugin name (full title in the tooltip), "+" adds an insert, a send
  takes two rows, and a latency line appears only for a plugin that declares a delay.
- **Left**: the selected channel, as today. Range selections still inspect only the active channel.
- **Right**: the left channel's direct output destination: its bus, else the master. Only one level is
  followed; select that bus to see what it feeds.
- **Sends**: a left click on a send's name in the left strip shows that send's FX or bus in the right
  strip. A right click opens the send menu (what a left click does today).
- **Output**: while the right strip shows a send, a left click on the left strip's Output button returns
  it to the output. Otherwise the button opens the output menu as today; a right click always opens it.
- The left send or Output button whose channel is on the right carries the `accent` selection edge.
- The view returns to the output when the selected channel changes, or the shown send is removed.
  Rerouting the output updates the right strip at once.
- **Master selected**: the left strip shows the master; the right position stays, empty. With no
  selection, the left strip shows its empty state and the right position is empty.
- The right strip is fully editable and shows the sections its channel's role has. Editing it never
  changes the selection, except that opening a rack selects its channel (FX Racks shows the selection). Inside it, send names and Output keep their menu behaviour (it never navigates).
- The two columns take two thirds of the drawer's height, through the fader, and sit on its bottom edge;
  the spare space stays empty under the header. The fader is never shorter than 208: in a lower drawer the
  columns are taller than two thirds and, if needed, scroll.
- The header and both strips scroll together; equal sections start at the same height and a section one
  channel lacks leaves its space blank, so faders, M / S and Output line up. Long names are ellipsised,
  with the full name in the tooltip.

## Commands

- **Show Next Destination in Second Strip** (new, no default key): cycles the right strip through the
  output and the left channel's sends. Listed in Actions and Commands search; unavailable when the left
  channel has no send.

The right strip's controls are pointer-only, as in D25; keyboard users select the bus to operate it.

## State

Which destination the right strip shows is view state: not saved, no undo step, does not dirty the
project. No project schema change.

## Acceptance

1. A track routed to a bus shows the bus on the right; a track with no bus shows the master.
2. Reroute the output, undo and redo: the right strip follows each time.
3. Click a send name: its FX channel appears on the right; click Output: the output returns. Right
   click opens the send and output menus. The new command cycles the same views.
4. Edit trim, an insert, a send, pan, fader and mute on the right strip: only that channel changes, the
   selection stays, each gesture is one undo step.
5. Select a bus, then the master: the bus shows its destination; the master leaves the right side empty.
   The drawer's width never changes and the header always describes the selected channel.
6. Remove the shown send and delete the shown bus: the right strip falls back without stale controls.
7. At 1024 × 640 and at a normal size, every section of both strips is reachable and rows stay aligned; in a
   tall window the columns take two thirds of the drawer.
8. A real-component snapshot matches the approved mockup.

## Evidence

[History and evidence](../Evidence/D109-Dual-Channel-Strip.md).
