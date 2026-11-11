# UI07 — Workspace chrome, menus, transport bar and the four tools

## Scope

Reshape the running window so the chrome described by [DESIGN.md](../UI/DESIGN.md) is what the composer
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

## Validation

2026-10-27, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

Automatic evidence:

- `rtk cmake --build build-style-kit` and `rtk ctest --test-dir build-style-kit
  --output-on-failure`: 1/1 passed. New checks: `menuBarHeight` token parity (tokens/sidecar/C++),
  each chrome glyph (rewind, loop, settings, play, stop, record) paints inside its 16-pixel box and
  leaves the corners clear, the drawn transport bar is a flat panel with one recessed edge (and paints
  nothing for an empty rectangle), the in-window menu bar is a flat band rather than the V4 gradient,
  an open menu item is an accent tile, and the menu font uses the kit body size.
- `rtk cmake --build build-tracktion-matched` and `rtk ctest --test-dir build-tracktion-matched
  --output-on-failure`: 4/4 passed. New `Tests/ChromeAndToolsChecks.h` covers: the loop range follows the
  selected part and never extends past it, survives play, and stays off after new/reopen; `addParts`/`deleteParts` are atomic and one
  undo per stroke; arrangement Paint adds contiguous bar-aligned parts and one undo removes the run;
  arrangement Erase removes the crossed parts and one undo restores them; Draw still creates exactly
  one part and Select never creates; piano-roll Paint writes repeated notes, Erase removes the hit note,
  both one transaction per stroke; File/Edit menus list exactly the documented registry entries with
  their live shortcuts and availability (Undo/Paste disabled while unavailable, Redo enabled after an
  edit); the settings menu holds audio settings and keyboard shortcuts; the transport glyphs expose
  icon names and the loop glyph mirrors the transport state; the four piano-roll tools run through the
  registry and never change the arrangement tool (and the reverse); each surface's tool keys stay
  inactive in the other surface's context; both new tool commands are
  discoverable in search; the menu row, search button, settings glyph and transport bar stay ordered
  and inside the window at 1024, 1240 and 1440 logical pixels.
- Renders inspected: `chrome-1024.png`, `chrome-1240.png`, `chrome-1440.png` (software snapshots of the
  whole window) and the re-rendered kit gallery `UI/ComposerStyleKit/Preview/ComposerStylePreview.png`.
  The part-start field is dropped at 1024 rather than clipped, the inspector divider no longer crosses
  the piano roll, and the transport glyphs read as back-to-start/play/stop/record/loop with the
  settings gear at the far right.
- Correcting stale fixtures: several older checks still clicked at a 130-pixel track column and at the
  removed `+`/`Draw` text buttons (rename Tab scroll, cumulative heights, part colour sampling, part
  keyboard/context-menu clicks, ruler seeking, quick track creation). They now derive positions from
  the live column width and assert the timeline content height instead of the removed button, and the
  command count moved from 76 to 81.

## Revision — 2026-10-27: the pointer carries the tool

`Composer::Style::toolCursor(Icon)` draws the tool's own 20-pixel glyph in a 26-pixel cursor image
with a dark one-pixel halo, caches one cursor per tool, and returns the platform arrow for Select.
Both surfaces set it: the piano roll from its canvas (tool changes apply immediately, not on the next
mouse move) and the arrangement from its timeline, where the ruler hand and the track-edge resize
cursor still win.

Automatic evidence: kit 1/1 and app 4/4 pass with new checks that Select is the arrow, that each tool
cursor is distinct, cached and never the arrow, that the roll shows pencil/brush/eraser and keeps the
note-handle resize cursor under Select but not under Erase, and that the arrangement shows the tool
glyph over the timeline while the ruler keeps its hand and a track edge keeps its resize cursor.

`Style::toolCursorImage` exposes the same artwork, so the render `tool-cursors.png` was inspected:
pencil, brush and eraser with a dark halo, legible both on the near-black canvas and over a mid-light
track colour, with the hotspot on the pencil/brush tip and the eraser centre.

Not claimed: no cursor was inspected on screen by automation (a software render cannot show the OS
pointer); its real hotspot feel and contrast over dense notes need the composer's eye.

## Revision — 2026-10-27: arrangement selector row removed

The composer asked to delete the `Parte da editare` / `Traccia` / `Inizio (quarti da 1)` row. It is
gone: `Arrangement` no longer owns a part combo, a track combo, a numeric start field or the
`juce::KeyListener` that applied them, and its tool row now holds nothing but Select/Draw/Paint/Erase.
Selection happens where the music is (click a clip, click a header, double-click to open or rename),
which also removes the last place where the surface could disagree with the model.

Automatic evidence after the change: kit 1/1 and app 4/4 pass. The retired `movePart` command drops
the registry from 81 to 80 actions, and the text-editing regression that used the removed start field
now uses the inline track-name editor instead (Backspace stays inside the field). Renders re-inspected:
the arrangement shows only the four tool glyphs above the timeline at 1024, 1240 and 1440 pixels.

Not claimed:

- No native gesture was performed here: mouse/trackpad use, menu opening, tool switching, painting,
  erasing and looping in the running app are the composer's check. The renders are software snapshots,
  not OS-window screenshots.
- No VoiceOver/accessibility inspection, listening, hardware, real-time/PDC, Windows, or audible
  loop-boundary behaviour.
- The window is not on `layoutWorkspace`; only the chrome rows use the kit metrics.

## Revision — dividers removed (2026-10-27, composer feedback)

The composer asked to stop separating sections with thin rules and to use margins or surfaces
instead. Removed here: the full-width horizontal rule under the menu row (it was the only thing
between File/Edit and the transport bar), the vertical rule between the channel strip and the
arrangement, and the kit's one-pixel right edge inside `paintChannelBackground`. Both areas are now
separated by the 12-pixel `workspacePadding` gap, the strip's own `panel` surface and the transport
bar's recessed edge. The rule is recorded in [UI/DESIGN.md](../UI/DESIGN.md#authority-and-scope) as
a general prohibition, and the mixer contract now describes gaps instead of one-pixel separators.

Automatic evidence: kit build + `ctest --test-dir build-style-kit` 1/1 and app build +
`ctest --test-dir build-tracktion-matched` 4/4 pass after the change. No GUI gesture, listening or
VoiceOver check was performed; the visual result is the composer's acceptance.

Still bearing a long rule and not touched here: the arrangement's fixed-column divider between track
headers and timeline (`Arrangement`), the folder guide segments, per-row track-header separators, the
piano-roll inspector column line in `MainComponent::paint`, and the horizontal line in the velocity
lane. They are candidates for the same rule in a later selected task.

## Revision — 2026-10-27: transport lamps

The composer asked for green Play and red Record on the transport bar when they are engaged. `ToolButton`
now accepts an active colour (`setActiveColour`); the default stays the accent, so loop and the four
tools are unchanged, while the app gives play the accent green and record the readable danger red.
A lit lamp keeps its colour while the button is disabled, because play and record are disabled exactly
while their state is the message; an unlit disabled glyph still greys out. No fill, border or underline
is added. The rule is recorded in [DESIGN.md](../UI/DESIGN.md#colour-and-state).

Automatic evidence: kit build + `ctest --test-dir build-style-kit` 1/1 and app build +
`ctest --test-dir build-tracktion-matched` 4/4 pass. New checks: a supplied lamp colour replaces the
accent on the toggled glyph, that glyph is not dimmed while disabled, an unlit disabled glyph stays
`disabled` grey, and the transport buttons hold accent/green for play, danger for record and accent for
stop and loop.

Not claimed: no GUI gesture, no listening and no VoiceOver check; the lamp contrast on the composer's
display is their acceptance.

## User acceptance and closure — 2026-10-27

The composer answered "perfetto" after using the workspace chrome and the transport lamps, and asked to
close the work in progress. UI07 is closed. The independent limits recorded above stay unchanged: no GUI
gesture sweep, listening, VoiceOver, minimum-window or Release evidence was produced here.
