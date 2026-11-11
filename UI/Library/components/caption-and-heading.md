---
name: Caption and heading
kind: component
kit: composer::style::font
status: app-local
source: [Source/ChannelStrip.cpp (pushHeading, caption), Source/RackEditor.cpp, Source/SettingsPanel.h]
tokens: [text, secondary]
used-in: [channel-strip, fx-rack, settings, side-drawers, startup]
snapshot: pending
---

# Caption and heading

- **Section heading**: 11-px uppercase `secondary` with spacing above, no rule (channel strip
  sections, browser groups, menu section headers at 12 bold).
- **Caption**: 10–11 px `secondary` beside or above a field or field group ("Zones", "Low"), or the
  label column of a labelled row (70 pixels in the channel strip, 160 in settings).
- **Readout**: a value with its unit in `secondary` small text ("Latency: 128 smp / 2.90 ms").
- **Page heading**: 16 px `text`.

Open issue (UI10.4): each surface builds its own captions and headings; one kit helper.

## Plan
Section headings and captions become one kit helper with UI10.4's shared strip sections.
