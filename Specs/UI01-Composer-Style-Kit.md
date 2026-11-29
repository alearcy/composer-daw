# UI01 — Composer style kit

## Scope

Create an importable rendering kit from the 2026-10-26 UI proposal for JUCE components backed by the existing Tracktion model. Include exact colour/layout tokens, custom control painting, folder/track/note/channel/meter primitives, a native preview, checks and Impeccable handoff files. Deliver an archive without applying the redesign to the running DAW.

## Invariants

- One Tracktion model/history and one application command registry; no routing or DSP changes.
- Name indentation is 16 logical pixels per folder level; mute/solo/record columns remain fixed on the left.
- Tool state uses icon colour only. No selected-tool underline, enclosing tile or text; retain keyboard focus and accessible names.
- Hybrid slot label is Plugin. Inspector Solo is not duplicated beside the track name.
- Slim contiguous mixer strips distinguish ordinary tracks, visual folders, FX returns, buses and Master.
- Dark-first semantic colours and a muted nine-colour track palette; readable labels are independently selected by luminance.
- Folder previews derive from real part start/length in project beats. Performance/meter inputs are host-owned; unavailable data is explicit.
- Existing source and root design documents remain unchanged until a separate adoption task.

## Evidence

[History and evidence](../Evidence/UI01-Composer-Style-Kit.md).
