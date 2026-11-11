---
name: Segmented control
kind: component
kit: none yet
status: app-local
source: [Source/Browser.cpp, Source/StartupChooser.h (StartupModeChoice), Source/AutomationControls.cpp, Source/RackEditor.cpp]
tokens: [field, peacock, text, secondary]
used-in: [side-drawers, settings, track-lanes, fx-rack]
snapshot: pending
---

# Segmented control

## Purpose
An exclusive choice among two to four options shown at once: Tracks | Racks | Plugins, Region |
Track, Show chooser | Reopen last | Start empty, LFO shapes, Arpeggiator modes.

## Anatomy
A `field` well holding touching segments; the lit segment is `peacock` with a `foregroundFor`
label, the others `secondary` text. Segments may be glyphs (LFO shapes) with the name in the tooltip.

## Metrics
Row height of its context (22–24). Equal-width segments unless labels differ a lot.

## States
hover lifts the label to `text`; disabled segments dim and are skipped by the keyboard; a segment
that applies only in another mode stays in place, dimmed, with a hint ("Notes mode only").

## Behaviour
Each segment is a registry command or a session edit with undo, as its owner defines.

## Do / Don't
- Don't use more than four segments; use a [menu button](menu-button.md).
- Open issue (UI10.3): four implementations today; becomes one kit `SegmentedControl`.
