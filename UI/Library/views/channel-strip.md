---
name: Channel strip
kind: view
kit: paintChannelBackground, paintLevelMeter, inspectorWidth
status: mixed
source: [Source/ChannelStrip.cpp, Source/ChannelStrip.h]
components: [slot-button, power-button, tap-button, knob, width-knob, fader, level-meter, mute-solo, track-state-button, automation-mode-chip, menu-button, text-field, caption-and-heading]
snapshot: snapshots/channel-strip.png
---

# Channel strip

## Purpose
The selected channel's full strip in the left drawer (`inspectorWidth` 208), one scrolling column.

## Anatomy (top to bottom, since UI10.4)
Name row with arm and monitor (audio monitoring on an audio track, whose arm is unavailable); TRACK (record mode "Global (Merge) ▾" for MIDI tracks, D78's "Transpose" caption with a *Follow* [checkbox](../components/checkbox.md) under it on MIDI and audio tracks (the registry's Follow global transposition), the "Delay"
caption with the track offset field and − / +, Chain and PDC wait readouts, Lanes); then the signal chain: INPUT (D100: the MIDI
input on a MIDI track, the physical audio input on an audio track), TRIM, INSERTS (the Plugin slot on
MIDI tracks only; an audio track's inserts start at FX 1; inserts with power and latency rows, "Add
audio effect…"), SENDS (tap glyph, name, level knob, dB readout, power), AUTOMATION (the mode chip,
full width), PAN / WIDTH, the fader with its dB scale and stereo meter and the dB readout, Mute /
Solo (Mono on master), OUTPUT. Section headings are drawn by `paintSectionHeading`; sections are
separated by spacing only; captions use a 62-pixel column. Insert and send rows keep 4 pixels
between them, so stacked slots never touch.

## Rules
- Neutral surface: no stripe, no colour wash; the [selection edge](../components/selection-edge.md)
  only. MIDI tracks label the first slot **Plugin**. M/S appear once.
- Every section stays reachable by scrolling; a hidden drawer gives its width back.

## Freeze point (D81)
On a track that holds parts the INSERTS list carries one **freeze point** row (16 high): the `freeze` icon (11 px),
"FREEZE POINT" in 10-px bold `accent` and a 1-px `accent` line to the right edge, dashed while the track is live and
solid while it is frozen. It sits after the last insert by default and is dragged between the inserts like a slot (a
2-pixel `accent` bar shows where it lands; right under the Plugin slot freezes the instrument only); `Move Freeze
Point Earlier / Later` do the same from the keyboard. One undo step; it does not move while the track is frozen.
Slots above the point of a frozen track are unloaded and locked: disabled (flat `panel`, `divider` edge, `disabled`
label ending in "· frozen"), power off and disabled, no latency row, tooltip "Track is frozen. Unfreeze to edit."
Slots below it stay live. Snapshots `snapshots/freeze-point-live.png`, `snapshots/freeze-point-frozen.png`.

## Disabled track (D83)
A disabled track's Plugin slot and inserts end their label with "· off" and carry the tooltip "Track is disabled.
Enable to open plugins."; a click on one shows that sentence as a call-out at the pointer instead of opening the
plugin. Bypass, order and removal stay available. Snapshot `snapshots/disable-strip.png`.
