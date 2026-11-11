# D54 — Track show/hide lists with saved view presets and keystrokes

Status: CLOSED 2026-10-30 — user acceptance: "perfetto chiudi task". Extends [D27](D27-Track-Folders.md) (folder collapse) and [D17](D17-Commands-And-Keybindings.md).

## Interview (2026-10-30)

- Every channel can be shown or hidden. A hidden channel loses its arrangement row but keeps playing (hide ≠ mute).
- A view preset stores the hidden channels and the collapsed folders. Ten named slots live in the document (undoable); each slot has a "Recall view preset N" command with an assignable keystroke.

## Acceptance

- **Track visibility list** (View menu, Commands): one ticked row per channel, a click toggles it; Show All; Recall submenu with live bindings; Save View Preset.
- **Hide selected tracks** (track menu and command), **Show all tracks**, **Save view preset** (slot menu, then a name prompt; replacing a slot is allowed), **Recall view preset 1–10** (disabled while empty).
- Recall: one undo step for visibility; folder collapse is restored as view state. Channels added after the save stay shown; deleted ids are ignored.
- Hidden flags and presets survive save/reopen; folders keep their header row even with every member hidden.

## Implementation

`composerHidden` track property; `composerViewPresets/VIEWPRESET {slot, name, hidden, collapsed}` stored by Tracktion `IDs::id` and folder id. `ProjectSession::trackHidden`, `setTracksHidden`, `viewPresets`, `saveViewPreset`, `recallViewPreset`. `rebuildRows` skips hidden channels. Fourteen appended command ids.

## Evidence

- Automated (2026-10-30): `ArrangementStateChecks::visibilityPresets` — hide removes the row without muting, slot/name validation, named save, recall with new-track and folder-state rules, one-step undo, empty slot, save/reopen. CommandChecks counts 187 actions.
- Native GUI gestures (menus, name prompt): not driven. Listening/hardware: not applicable (playback untouched by design, not verified by ear).
