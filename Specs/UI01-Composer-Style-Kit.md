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

## Delivery

`UI/ComposerStyleKit/` contains the kit and its integration contract. `UI/ComposerStyleKit.zip` is the portable handoff. JUCE and Tracktion are external existing dependencies, not bundled in the archive.

## Validation

2026-10-26: Debug kit, native preview app and checks built with the existing paired JUCE checkout. Style CTest passed 1/1, covering exact nesting/fixed columns, narrow/large-depth geometry, preview timing/clipping and invalid input, text/glyph contrast, borderless tool state, token/Impeccable parity and native PNG rendering. The gallery render was visually inspected and confirmed after correcting meter/scale spacing. A separate CMake consumer imported, linked, built and executed successfully, with preview/tests disabled by default. The archive is source/docs/tokens/reference/preview only; ZIP integrity is checked during packaging.

No existing application source or root design authority changed. Native preview window launch/gestures, VoiceOver, complete DAW adoption, listening, real-time/PDC, Windows and hardware remain separate, unverified evidence. See [kit validation](../UI/ComposerStyleKit/VALIDATION.md).
