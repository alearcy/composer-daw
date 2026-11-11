---
name: Settings
kind: view
status: app-local
source: [Source/SettingsPanel.h, Source/AudioSettingsPanel.h, Source/StartupChooser.h (StartupModeChoice)]
components: [list-row, text-field, segmented-control, menu-button, checkbox, caption-and-heading]
snapshot: pending
---

# Settings (D96)

One Settings… window. A `panel` sidebar (180) with the search field and categories (Audio, MIDI,
Plugins, Editing, Automation, Keyboard shortcuts, Startup); the selected one a `field` row with the
selection edge; a match count in 10-px `secondary` while searching. On `background`, the page under a
16-px heading, or "Results for …" grouped by 11-px `secondary` category names. Rows: a 160-pixel
`secondary` label, the control, an optional 11-px caption under it. Spacing, never rules.
