# D18 — Fluid track resizing and five height presets

## Status

Implemented and automatically verified, 2026-10-25. Native gesture and accessibility acceptance remains manual. D19 not started.

## Acceptance

- Resize an individual arrangement track smoothly by dragging its lower edge. Show a vertical-resize cursor and update the header, lane, parts and note previews together; do not snap continuous dragging to presets.
- Offer a **Track Height** submenu in the track context menu with exactly five named presets: **Micro**, **Mini**, **Normal**, **Big**, **Jumbo**. Indicate an exact preset match; an intermediate custom height must not falsely mark a preset.
- Define and document the five logical-pixel heights and safe minimum/maximum during implementation, keeping Normal consistent with the existing default where practical. Compact layouts must accommodate D19 without overlapping controls or losing access to actions.
- Track heights are independent. Keep the header column fixed horizontally and aligned during vertical scrolling. Variable heights must be respected by hit testing, selection, part creation/movement, recording previews and the Add Track affordance.
- Retain heights across save/reopen using Tracktion-backed project state, with a safe Normal fallback for older projects or invalid values. Reuse Tracktion history; one completed resize gesture is one undoable change, not one per mouse movement. Escape cancels the resize without changing musical content.
- Preserve track range selection, context menus, clip editing and the independent MIDI-editor divider gesture. Resizing must never move parts or alter notes/routing.

## Actions and shortcuts

- Register each of the five preset actions and keyboard-accessible **Increase Track Height** / **Decrease Track Height** equivalents for continuous resizing in the D17 shared registry.
- All actions appear in the Actions/keyboard configuration list and Commands search, support assignable keystrokes, and share the same operation as mouse/menu entry points. Defaults may be unassigned to avoid conflicts.
- Commands act on the selected track; a context menu targets its clicked track consistently with existing track selection. Disable commands without a valid target or at the relevant height limit. Show live binding hints.

## Validation required

- Automated: independent variable-height layout/hit tests, all presets and custom heights, bounds, cancellation, one-step undo/redo, persistence/legacy fallback, scrolling and existing editing regressions; command discovery, remapping, disabled states and menu hints.
- GUI launch and gestures: native edge dragging, every preset, multiple tracks, both scroll axes, compact/minimum-window layouts, keyboard focus and accessibility. Record separately from automatic tests.
- Listening and hardware: not required for layout changes; no audio-thread or scheduling changes in scope.

## Evidence

[History and evidence](../Evidence/D18-Track-Heights.md).
