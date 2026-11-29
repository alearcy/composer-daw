# UI07 — Workspace chrome, menus, transport bar and the four tools

## Scope

Reshape the running window so the chrome described by [DESIGN.md](../UI/Library/README.md) is what the composer
actually sees, and give both editing surfaces the same four tools.

In scope:

- One drawn chrome order: a flat in-window menu bar (File, Edit), a recessed transport bar, then the
  editing area. A settings glyph sits at the right of the menu bar and holds Audio settings and the
  keyboard-shortcuts editor for now.
- File menu: new, open, save, save as, import MIDI, export MIDI. Edit menu: undo, redo, copy, paste,
  duplicate, delete. Every row is a projection of the shared command registry: same name, same live
  shortcut description, same enablement. No second action list.
- A drawn transport bar with kit glyphs for back-to-start, play, stop, record and loop, plus the
  position/tempo readouts and the command search button.
- Select, Draw, Paint and Erase as borderless 16-pixel kit glyphs in 28-pixel targets, with
  independent arrangement and piano-roll tool state, registry commands with default bindings,
  discovery in Commands search and live shortcut tooltips.
- Real behaviour behind the two new tools: Paint repeats parts (arrangement) or notes (piano roll)
  along the stroke, Erase removes everything the stroke crosses, and each stroke is one Tracktion
  transaction.
- The pointer shows the armed tool (pencil, brush, eraser) as the mouse cursor on both editing
  surfaces, from the kit; Select keeps the platform arrow, and a resize edge, the ruler hand or a
  text field keeps its own cursor.
- Loop: enabling it repeats the selected part (an empty project falls back to the whole arrangement);
  the loop is view state and is not saved with the document.
- The editor's `X` close affordance becomes the kit `close` glyph, so no text button remains in the
  chrome rows.
- The arrangement loses its selector row (`Parte da editare`, `Traccia`, `Inizio (quarti da 1)`)
  entirely: the only chrome left above the timeline is the four tools. Parts and tracks are chosen by
  clicking them on the surface, the part is renamed inline, and `command::movePart` retires with the
  numeric start field (its persisted ID stays reserved and it is never registered).
- Removal of the duplicate toolbar buttons (`+ Traccia`, `+ Parte`, `Duplica parte`,
  `Elimina parte`, `Track...`, `Importa MIDI`, `Esporta MIDI`, `Sposta`, the timeline's `+`) because the
  context menus, the commands and the new menus already own those actions.

Out of scope, and owned by other tasks:

- Moving the whole window onto `layoutWorkspace`: the chrome rows use the kit metrics and are checked
  for containment, but the arrangement/inspector/editor grid still comes from the app.
- User-editable loop ranges, loop points per arrangement section, punch recording.
- Trackpad/mouse gesture acceptance, VoiceOver, listening, hardware and Windows.

## Invariants

- One Tracktion model, one undo history, one command registry. Menus, glyphs, context menus and the
  command search all resolve to the same entries; nothing calls a model function directly.
- The menu row is in-window rather than the macOS system bar so the same chrome, palette, commands
  and shortcut hints exist on Windows later. The OS title bar, native file dialogs and plugin-owned
  windows stay untouched.
- Paint and Erase validate the whole stroke before mutation and commit one transaction per stroke, so
  one undo restores exactly what the stroke did.
- The piano roll and the arrangement keep independent tool state (D14): changing one never moves the
  other, and the active tool is a glyph colour, never a tile, underline or enclosing fill.
- The pointer follows the tool, but never overrides a stronger affordance: hovering a note handle
  still promises a resize (except with Erase, which deletes instead of resizing), the ruler still
  shows the hand, and text fields keep the I-beam.
- Loop is view state: it is not saved in the `.composer` document, and a new or reopened composition
  starts with the loop off.

## Design decisions

- The settings glyph is one menu, not a settings dialog: it lists the two system-level commands today
  and grows only by adding registry entries.
- Tool bindings: arrangement `V`/`B`/`P`/`E`, piano roll `1`/`2`/`3`/`4`, loop `L`. Appended to the
  command enum, never renumbered, so existing `keybindings.xml` files keep working.
- Tool keys are context-aware: the arrangement's keys are unavailable while the piano roll has
  focus, and the roll's keys are unavailable from the arrangement, so a stray letter can never
  switch the other surface's tool. Both tool sets stay discoverable in Commands search.
- Painted parts are bar-aligned and contiguous, using the same 16-beat default length as Draw, so a
  Paint stroke reads as one musical run instead of a ragged pile of clips.
- The numeric part-start field disappears on narrow windows instead of clipping the selector row.

## Later decisions

Decisions taken during feedback. Where they differ from the text above, they win.

- The pointer shows the armed tool on the piano roll and arrangement. The arrangement's part / track / start selector row is removed. Sections are separated by gaps and surfaces, not rules. Play lights green and Record red.

## Evidence

[History and evidence](../Evidence/UI07-Workspace-Chrome.md).
