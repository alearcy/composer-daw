# D96 — One Settings window with categories and search

## Status

Requested 2026-11-09; mockup approved by the user 2026-11-09 ("Approvo"): board "Settings · one window,
categories and search" of [Settings and Startup Loading](https://claude.ai/artifact/Hq7LePESbpfweCnZLE7aFC).
Builds on [UI07](UI07-Workspace-Chrome.md) and [F05](F05-Native-Menu-Bar.md) (the settings glyph and the app menu).

## Requirement

1. **One entry.** The settings glyph and the macOS app menu (File on Windows) hold one entry, **Settings…**,
   a registry command with ⌘, by default (Audio settings moves to ⌘⌥,), assignable, in Commands search.
2. **One window.** It holds every application setting, grouped by category in a list on the left: Audio, MIDI,
   Plugins, Editing, Automation, Keyboard shortcuts, Startup. The selected category's page fills the right.
   Per-document settings (timecode, tempo) stay where they are.
3. **Pages reuse the existing surfaces.** Audio is the Audio settings panel unchanged (device, channels, input
   groups, metronome level, low latency); Plugins the plugin scan list; Keyboard shortcuts the keybindings editor;
   MIDI the chase toggle and the Tap tempo MIDI trigger; Editing the legato overlap; Automation the Touch glide;
   Startup the reopen-last-session toggle ([D97](D97-Startup-Session.md)).
4. **Search.** The field has focus on open. Typing filters the categories to those holding a match, with a count,
   and the page reads "Results for …" with the matching settings grouped by category. A match is on a setting's
   name, its caption or its keywords. Escape clears the query; a second Escape closes the window.
5. **Existing commands open their page.** Audio settings, Settings: Automation…, Configure keyboard shortcuts and
   Discover plugins stay registered (bindings are kept) and open the window on their category.
6. Changes apply at once, as before; application settings never dirty a document or enter its undo history.

## Difference from the board

A search result row is a link to its category's page (click or Return opens it), not the live control itself:
the Audio and Plugins pages are composite JUCE/Tracktion surfaces whose controls cannot be lifted out one by one.

## Acceptance

- The settings menu holds only Settings…, with its live binding; the Settings command is in Commands search.
- Each category opens its page; Audio settings and the other legacy commands open the window on their page.
- The search narrows categories and rows ("latency" leaves Audio and Plugins; "click" finds the metronome level).
- `Tests/ChromeAndToolsChecks.h` covers the menu and the search model.
