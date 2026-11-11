---
name: Command palette
kind: view
status: app-local
source: [Source/Commands.h (CommandPalette)]
components: [text-field, list-row]
snapshot: snapshots/command-palette.png
---

# Command palette

App-local, Spotlight-style search over the whole command registry (⌘⇧P on macOS, Ctrl-Shift-P
elsewhere, plus the Commands… button). A search field over result [rows](../components/list-row.md)
with each command's live shortcut right-aligned in `secondary`. The owner restores the originating
focus and context before invoking, so context-aware commands act where the user was.
