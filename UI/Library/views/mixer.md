---
name: Mixer
kind: view
kit: paintChannelBackground, ChannelRole, paintLevelMeter, channelWidth, channelGap
status: mixed
source: [Source/Mixer.cpp, Source/Mixer.h, Source/ProjectSession.h (MixerSection)]
components: [slot-button, power-button, tap-button, knob, width-knob, fader, level-meter, mute-solo, track-state-button, automation-mode-chip, chip, knob-cell, range-overlay, menus]
snapshot: pending
---

# Mixer

## Bank
Strips 92 wide, touching, separated only by the `background` gap; a small bank is never stretched.
Folder children sit under their folder bar (no group rail). FX returns, buses and master dock right
with their role accents; a bus folder's bus leads its members. Send and bus-output cables hang in a
band under the strips in role accents, lit when they touch the selection. Range and marquee use the
[range overlay](../components/range-overlay.md).

## Strip, top to bottom
Scrolling part, by the **Sections** toggles (saved view state, default Inserts + Output): Input
(2 rows), Trim (34 knob + value), Inserts (slot + power, 20-pixel rows), Sends (two rows each: tap
glyph, level knob and dB above; slot and power below; the empty "+" keeps the upper row disabled),
Record (arm, monitor). Fixed bottom, never scrolled: automation mode chip, Pan and Width (master: pan
only), M/S (MONO on master) and ◆, fader 38 wide with a 14-pixel meter on its law, dB readout,
output, and the name box tinted by the track or role colour. A macro column (72 wide, 3-pixel cap,
◂ to close) can open right of a strip.

## Rules
- Spacing (approved 2026-11-11): the strip has 8 px top, 5 px side and 6 px bottom padding; its
  sections (TRACK, Input, Trim, Inserts, Sends, Automation, Pan / Width, Fader, M/S, Output + name)
  are groups 12 px apart with 3 px between rows inside a group. Never rules between them.
- A strip's colour tints only its name box, never its background; selection uses the
  [selection edge](../components/selection-edge.md).
- Fader caps of routing channels take their role colour.
- The Sections menu stays open while toggling (UI10.6, approved); each toggle is a registry command.
- Approved (UI10.4): the Record section becomes TRACK at the top of the strip, and Mute / Solo move
  under the fader readout, above the output.
