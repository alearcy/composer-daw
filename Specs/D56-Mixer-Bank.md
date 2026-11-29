# D56 — Mixer bank, FX/bus/master docked right

Status: DONE 2026-10-31, accepted by the user (graphic refinements deferred to later tasks). Implements the mixer contract in [`UI/DESIGN.md`](../UI/Library/README.md) ("Workspace and mixer"); reuses [D25](D25-Track-Inspector.md) strip semantics, [D26](D26-FX-And-Bus-Tracks.md) roles, [D27](D27-Track-Folders.md) folders, [D54](D54-Track-Visibility-Presets.md) visibility, [D11](D11-Track-Context-Menu.md), [D20](D20-Inline-Track-Renaming.md), [D55](D55-Header-Track-Meter.md) meters.

## Interview (2026-10-30)

- **Place**: a Piano Roll / Mixer tab switch in the lower panel; each view keeps its own working state. The switch is a registry command.
- **Strip** (92 px, touching, gap-separated): name, input, trim, plugin/inserts, sends, output, record arm/monitor, pan, width, M/S, fader with dB value and post-fader stereo meter.
- **Height**: sections are toggled for the whole bank from a mixer menu and one command per section; fader and meter always stay visible at the bottom, the upper part scrolls vertically when it does not fit.
- **Folders**: a folder bar (name + disclosure) above its children (rails, collapse and the bus folder's place were revised, see below.)
- **Selection**: shared with arrangement and inspector. With a multi-selection, moving a control on a selected strip moves all selected strips: fader by the same dB delta, pan relative, M/S/arm/width/trim applied to all; one undo step. A control on an unselected strip moves only that strip.
- **Dock**: FX returns, buses (bus folders included) and Master stay fixed right with their role accents (`ChannelRole`), in that order; only ordinary tracks scroll horizontally.
- **Visibility**: hidden channels (D54) have no strip; a collapsed folder shows only its bar. No mixer-specific visibility.
- **Persistence**: visible sections and the active lower tab are stored in the document (view state, not undoable).
- **Gestures**: right-click on the name opens the D11 track menu; double-click renames inline (D20), and Tab/Shift-Tab commit and edit the next/previous strip's name, wrapping round; drag reorders tracks (same order as the arrangement, one undo step); double-click or Option-click resets fader/pan/width/trim, as in the inspector.

## Acceptance

- The bank never stretches to fill empty space; strips use the kit painters (`paintChannelBackground`, `paintLevelMeter`, `paintWidthKnob`, satin fader caps).
- Every strip control reads and writes the Tracktion channel; the inspector and arrangement headers update live and vice versa.
- Gang: relative dB fader moves clamp per channel at the fader range without losing the others' offsets within one gesture; one undo step per gesture.
- New commands (tab switch, each section toggle) appear in Commands search and keybindings, with live bindings in menus.
- Folder bar, dock order, hidden/collapsed filtering, reorder and gang survive save/reopen and undo/redo where they are model changes.

## Later decisions

Decisions taken during feedback. Where they differ from the text above, they win.

- Pan and width are always shown (no section toggles for them). Meters have dB ticks and follow the fader law over the fader travel.
- Sends list only assigned sends, then a "+" slot. Send rows: pre/post glyph, slot, level knob (dB bubble while turning), power.
- A bus folder's bus strip leads its members under the folder bar. Holding and sweeping M or S applies one state in one undo step. Mixer folder open state is separate from the arrangement's and saved.
- The name sits at the bottom in a box tinted with the strip colour or role accent; the strip colour washes the strip; no group rail.
- Vertical fader caps are 22 × 40; FX, bus and master caps carry the role accent.
- Cables under the strips: red for sends, blue for outputs to a bus; those of the selection are lit.
- Editor and Mixer are side-by-side toggles in the status row (⌘E, F3); no tabs inside the panel.

## Evidence

[History and evidence](../Evidence/D56-Mixer-Bank.md).
