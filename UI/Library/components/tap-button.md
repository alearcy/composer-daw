---
name: Tap button
kind: component
kit: Icon::sendPre / sendPost exist; app ChannelStrip::TapButton paints its own
status: app-local
source: [Source/ChannelStrip.h (ChannelStrip::TapButton)]
tokens: [text, accent]
used-in: [channel-strip, mixer]
snapshot: pending
---

# Tap button

## Purpose
A send's pre/post-fader switch as a glyph: the tap branches above the fader cap for pre, below it
for post. Toggle on = pre-fader.

## Metrics
12 wide in mixer send rows, 22 in the channel strip.

## Do / Don't
- Open issue (UI10.3): use the kit `sendPre`/`sendPost` icons instead of a private painter.
