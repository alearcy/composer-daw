---
name: Mute and solo
kind: component
kit: composer::style::MuteSoloButton (colours::solo, colours::oxblood)
status: kit
source: [Source/Arrangement.cpp, Source/Mixer.cpp] (subclasses for sweep gestures)
tokens: [oxblood, solo, field, text, controlEdge]
used-in: [track-header, channel-strip, mixer]
snapshot: snapshots/shared-controls.png
---

# Mute and solo

## Purpose
The only two lamps of headers and strips.

## Anatomy
Small "M" and "S" buttons. Off: `field`/`panel` fill, `text` letter. On: mute `oxblood` fill with a
light letter, solo `solo` yellow with a dark letter. The master has MONO (44 wide) instead of solo.

## Metrics
Track header 22 × 20 (16-pixel targets below 30-pixel rows); mixer strip row 22; channel strip 28.

## Behaviour
Registry commands per track; mixer strips support a sweep gesture across strips. Never repeated
beside the track title when M/S are already shown below.

## Do / Don't
- Don't use oxblood or yellow for anything else in a header or strip.

Unlit, it draws the 1-pixel `controlEdge` edge inside its bounds (`paintControlEdge`, `divider` while disabled); lit, the fill stands alone. See the control edge in [foundations](../foundations.md).
