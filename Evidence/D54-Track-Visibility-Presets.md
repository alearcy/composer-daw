# D54 — Track show/hide lists with saved view presets and keystrokes · evidence

[Specification](../Specs/D54-Track-Visibility-Presets.md)

## Implementation

`composerHidden` track property; `composerViewPresets/VIEWPRESET {slot, name, hidden, collapsed}` stored by Tracktion `IDs::id` and folder id. `ProjectSession::trackHidden`, `setTracksHidden`, `viewPresets`, `saveViewPreset`, `recallViewPreset`. `rebuildRows` skips hidden channels. Fourteen appended command ids.

## Evidence

- Automated (2026-10-30): `ArrangementStateChecks::visibilityPresets` — hide removes the row without muting, slot/name validation, named save, recall with new-track and folder-state rules, one-step undo, empty slot, save/reopen. CommandChecks counts 187 actions.
- Native GUI gestures (menus, name prompt): not driven. Listening/hardware: not applicable (playback untouched by design, not verified by ear).
