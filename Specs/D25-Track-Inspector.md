# D25 — Full channel-strip track inspector

Status: CLOSED 2026-10-26 — user acceptance after six feedback rounds. Implementation, automated checks and rendered evidence are recorded below; native GUI gestures, listening, latency/PDC and physical-hardware evidence remain open as recorded and are not claimed by the closure.

## Reference and layout

![Logic inspector reference](Assets/D25/logic-inspector-reference.png)

Place the selected track's complete channel strip to the left of the sequencer, separate from the fixed arrangement track-header column and the piano-roll note inspector. Use Logic's channel-strip organization as a functional reference, not its dark theme: retain PRODUCT.md and DESIGN.md's native ivory/green/rust system. Full region-inspector parity and a second output strip are not required by this request.

## Scope

- Show track identity/type, input routing, input gain/trim, instrument and serial FX slots, bus sends and output destination, pan, meters, full fader with numeric level, mute and solo; retain applicable arm/monitor access.
- Input trim is an audio-channel stage before inserts, not hardware preamp gain, MIDI velocity or the output fader. Define exact signal order, ranges, pan law and meter taps before implementation.
- FX 1 retains the current hybrid instrument workflow, including VirtualExternal. Add working external audio-effect inserts after the instrument, with add/remove, editor, bypass and ordering operations. No bundled effects; plugin-format support must not claim deferred CLAP hosting.
- Bus sends expose destination, level and explicit pre/post-fader behavior; output routing remains distinct from sends. Reuse D26's routing model.
- Selection refreshes every control using stable identity; no selection has a clear empty state. Do not accidentally edit every track in a range selection; initially inspect the active track only.
- Keep all sections reachable at minimum window size using suitable scrolling/resizing; preserve sequencer space, fixed headers, editor open/close state, keyboard access and meaningful accessible names. Add an inspector visibility command.

## Acceptance

Select multiple hybrid and bus/FX tracks in turn and edit each channel independently. Verify inserts, trim, pan, fader, sends, output, metering, undo/redo and persistence. Compare native layout against the reference at minimum and normal sizes. Prove actual signal flow separately from UI appearance; include plugin latency/PDC and safe reconfiguration checks where relevant.

## Shared requirements

Use Tracktion state, routing and history, not a parallel UI model. Musical changes support undo/redo and save/reopen; view-only changes do not dirty the project. Preserve older projects and stable track identities. Every new user action uses the shared D17 command registry, appears in Actions/keyboard shortcuts and Commands search, supports a user-assigned keystroke, and exposes live bindings in menus/tooltips. Preserve context-aware availability and native text editing.

## Manual acceptance

1. Select a hybrid track: confirm the strip shows Input (MIDI/audio), Trim, Plugin, Inserts, Sends, Output, Pan, Fader with meter, Mute and Solo, and that the arrangement starts to its right at both minimum and normal window size.
2. Load an instrument and two external effects; confirm `FX 1` is the instrument, the effects follow it, bypass the instrument with its power glyph and confirm it goes silent while keeping its editor, bypass one insert and confirm the audio changes, then move it earlier/later and confirm the order and the undo steps.
3. Drag the trim, pan and width knobs and the fader; confirm each drag is a single undo step, width at 0% collapses to mono and 200% widens, the meter follows the fader, the dB scale is readable, and double-click returns each to its default.
4. Confirm no strip control shows a focus ring, that arm/monitor in the strip and in the track header are the same icons and the same state in both directions, and that a left click on an insert opens its editor while a right click opens the slot menu.
5. Toggle mute and solo on a channel and confirm the header and strip lamps agree: red for mute, yellow with dark text for solo.
6. On a send row, turn the level knob and flip PRE/POST; confirm the level and the pre/post behaviour change and undo in one step. Bypass the send with its power glyph and confirm only the wet path disappears. Insert a third effect *between* two existing inserts from the slot menu and confirm the order.
7. Use *New FX send…*, choose an effect, and confirm the FX return, its insert and the send slot with its knob appear in one step.
8. Select a bus and an FX return in turn and confirm the strip switches to their sections (no instrument slot), that sends appear only where they are accepted, and that a range selection still inspects only the active channel.
9. Hide the inspector with the command and a user-assigned shortcut, confirm the sequencer takes the width back, then show it again; save, reopen and confirm trim, inserts, bypass states, pan, fader, sends and output are restored.
10. Delete every channel and confirm the strip shows the empty state rather than stale controls.

## Later decisions

Decisions taken during feedback. Where they differ from the text above, they win.

- Strip order: input → trim → inserts → sends → pan / width → fader and meter → mute/solo → output (the shared section model of UI10 now governs it).
- Trim and pan are knobs; the fader is the only long throw, with a dB scale and range −100..+6 dB following the fader law. Section captions are plain words; the fader and the role have none.
- Strip controls take no keyboard focus. Record arm is one state with the track header; arm and monitor use the same glyphs, on the channel-name line; a long name truncates.
- FX 1 is the instrument slot (no separate Plugin slot). A left click on a loaded insert opens its editor, right click opens the menu; inserts can be added before or after a slot and reordered. Instrument and inserts have a power-glyph bypass.
- Sends are listed one per row: pre/post, slot, level knob, dB readout, power; level and power edits are live. "New FX send…" creates the FX track, loads the chosen effect, creates the send at 0 dB post-fader and keeps the source selected.
- Width is 0–100 % (0 = mono, 100 % = untouched stereo), a mid/side stage after the trim and before the inserts.
- Mute is red and solo yellow everywhere. A control never rebuilds the strip inside its own callback.

## Evidence

[History and evidence](../Evidence/D25-Track-Inspector.md).
