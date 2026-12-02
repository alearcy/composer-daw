# D110 — Project templates and track preset recall

Status: spec and mockup approved 2026-12-02 ([Clef D110 canvas](https://claude.ai/artifact/AEz5toWviPFUykjMZVBp8M),
boards 1–6). Implemented 2026-12-02; automatic checks pass, GUI acceptance confirmed by the composer (2026-12-02); done, merged in #21 with CI green on main. Extends [D94](D94-Browser.md) (track presets, library rules, Tracks segment),
[D98](D98-Startup-Chooser.md) (startup chooser), [D100](D100-MIDI-And-Audio-Tracks.md)/[D101](D101-Track-Search-Band.md)
(track creation menu and the band's "+") and [D89](D89-AI-Assistant-MCP.md) (tool layer, MCP, confirmations).

## Interview (2026-12-02)

The composer chooses at save time whether a template keeps its parts. Templates are picked in the startup
chooser, in File › New from Template, by a default template, and in a dialog that Cmd-N opens with the default
preselected. The template library is managed like the preset libraries. Track presets are recalled from a
submenu by category in the "+" and empty-space menus only (not in a track's own context menu). A template can be
opened, edited and saved back. Every action is a command and reachable over MCP.

## Project templates

- **Library**: `~/Music/Composer DAW/Templates`, created on first use; a category is a folder, a template is one
  `.cleftemplate` package with the `.clefproject` layout (document plus its `Audio/` when it holds audio).
  Management as D94: new/rename/delete category, rename/delete/move template, Reveal in Finder, delete to the
  macOS Trash, a non-empty category asks first. No factory templates.
- **Save as Template…** (File menu): a kit dialog with name, category (existing or new) and **Include parts**
  (off by default; the kit dialog has no checkbox, so it is a two-item choice, Off / On). A name clash asks Overwrite / Keep both ("Name 2") / Cancel. The open document is unchanged
  and keeps its own path.
  - Always kept: tracks and folders with names, colours, heights, roles and order; instruments with full state;
    racks and inserts; mixer, sends, inputs and outputs; automation lanes; tempo and meter maps; markers and
    locators; arrangement sections; project settings (sample rate, grid, key, view state).
  - Only with Include parts: MIDI and audio parts, takes, chords, automation points. Audio files used by the
    kept parts are copied into the template's `Audio/`.
- **New from a template** creates an untitled document holding the template's content. It is never linked to the
  template: the first Save asks for a path (as a new document does) and copies the template's audio into the new
  project's `Audio/`. It is not added to recent sessions until saved. Missing plugins behave as on project open.
- **Default template**: one template or Empty (the default), per user. Set from the template's context menu in
  the chooser and in the File › New from Template submenu (a check marks it). A deleted or moved default falls
  back to Empty with a status-line notice.
- **Template package**: Project.xml, `Audio/` and `Frozen/` as a `.clefproject`, plus `Template.xml` (`parts` flag) so a
  listing never reads the document. Edit Template recomputes the flag on Save. Without parts a frozen track opens
  unfrozen (D81: its file is not in the package).
- **Edit Template**: opens the template as the document; the title reads "Template: name". Save writes back into
  the template package; Save As saves an ordinary project and leaves template mode. Editing never touches recent
  sessions. Session recovery (D108) treats it like any document.

## Choosing a template

- **Startup chooser (D98)**: its left column gains a segmented control **Recent | Templates**. Templates lists
  Empty, then the categories and their templates; the right pane shows the selected template's name, category,
  "Includes parts" or "Structure only", and its active plugins (D97 reader, as for a session). **New session**
  creates from the selected template on the Templates segment and from the default on Recent. Return or
  double-click on a template creates from it. Its context menu: Set as Default, Edit Template, Rename, Reveal in
  Finder, Move to Trash.
- **File › New… (Cmd-N)**: asks to discard unsaved changes as today, then shows the same chooser panel on its
  Templates segment with the default preselected; Return creates, Escape cancels and keeps the current document.
- **File › New from Template ▸**: Empty, then one submenu per category with its templates; the default carries a
  check. Choosing an item creates from it directly.
- **File › New from Default Template**: creates from the default without the chooser.
- **File › Edit Template…** shows the same chooser panel on Templates, its primary button reading **Edit ↩**
  (mockup board 2's panel).
- While the New… or Edit Template… panel covers a document the registry is held, as for a recovery chooser: only New…,
  Set Selected as Default, Clear Default, Search actions and the keybindings stay available.
- Template library management in the chooser's context menus: rename, move to a category, Reveal in Finder, Move to
  Trash for templates; new category, rename, Reveal in Finder, Move to Trash (asks when not empty) for categories.
  A renamed or moved default stays the default.

## Track preset recall

- The track creation menu (D100: the band's "+" and the empty-space menu of the sequencer track column and the
  mixer) gains **New from Track Preset ▸** after the creation kinds: one submenu per category with its presets, or
  "No track presets" disabled. A preset is created exactly as a double-click in the Browser's Tracks segment
  (D94: below the selection, else D93 placement; a folder preset brings its children; one undo step).
- The command **Tracks: New from Track Preset…** shows the same preset menu at the track band's "+", so the recall
  has a keystroke. A track's own context menu is unchanged.

## Commands

Registry, Actions list, Commands search, assignable keystroke (D17), live bindings in menus:
File: New… (existing `newDocument`, new behaviour, keeps Cmd-N), File: New from Default Template, File: Save as
Template…, File: Edit Template…, Templates: Set Selected as Default, Templates: Clear Default, Tracks: New from
Track Preset…. Per-template and per-preset menu items are dynamic lists, as Open Recent entries, not one command
each.

## MCP and assistant tools

Added to the D89 tool layer, same rules (message thread, one undo step per call, confirmation before files or
discarding work, stable identities):

| Tool | Behaviour |
|---|---|
| `list_track_presets` | categories, presets, kind and track count |
| `load_track_preset` | category + name, optional before-track or folder; returns the created track ids and the missing-reference notice |
| `save_track_preset` | track id, name, category, `on_clash` (overwrite / keep_both / fail); asks with the path |
| `list_project_templates` | categories, templates, includes-parts flag, default |
| `save_project_as_template` | name, category, `include_parts`, `on_clash`; asks with the path |
| `new_project_from_template` | category + name, or empty, or default; asks (discards the open document) |
| `set_default_template` | category + name, or empty |

Editing a template and library management (rename, move, delete) stay app-only.

## Out of scope

Factory templates; a template thumbnail; per-track selection when saving a template; recalling a preset that
replaces an existing track; template versioning; syncing libraries across computers.

## Acceptance

- Automatic: template round trip with and without parts (structure, plugin state, routing, tempo/meter,
  markers, audio copied); new-from-template is untitled and first Save copies audio; default fallback when the
  file is gone; overwrite / keep both; Edit Template saves back; Cmd-N chooser preselects the default and Escape
  keeps the document; creation-menu preset item creates as the Browser double-click; every MCP tool including
  refused confirmations; commands counted.
- GUI: chooser Templates segment, Save as Template dialog, File menus, "+" and empty-space submenus, snapshot
  against the approved mockup.
- CI green on the pull request.

## Evidence

[History and evidence](../Evidence/D110-Project-Templates-And-Track-Presets.md).
