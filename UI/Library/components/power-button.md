---
name: Power button
kind: component
kit: none yet
status: app-local
source: [Source/ChannelStrip.h (ChannelStrip::PowerButton)]
tokens: [accent, secondary, disabled]
used-in: [channel-strip, mixer, fx-rack, side-drawers, plugin-window]
snapshot: pending
---

# Power button

## Purpose
On/off (bypass) for inserts, sends, racks, nodes, Monitor FX slots and the sidechain.

## Anatomy
The power glyph only: `accent` when on, `secondary` when bypassed, `disabled` when unavailable.
`paintGlyph` paints it for surfaces that draw rows instead of hosting buttons. `onAccentFill` inverts
it inside an accent-filled control.

## Metrics
Channel strip column 26; mixer insert 16, mixer send 14.

## Behaviour
A registry command or session edit, one undo step. A node's power button is mappable to a macro.

## Do / Don't
- Open issue (UI10.3): lives inside `ChannelStrip` but is used by five surfaces; moves into the kit.
