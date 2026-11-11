# UI authority

This folder is the single source of truth for how Composer DAW looks. There is no root `DESIGN.md` and no `.impeccable/` folder; do not create either.

## Precedence

1. `ComposerStyleKit/Source/ComposerStyle.h/.cpp` — the rendering authority: the constants and painters that actually paint the window.
2. `DESIGN.md` — the design contract: palette roles, geometry rules, tool and note semantics, adoption state, evidence boundaries. Token-bearing frontmatter, checked against the C++ constants.
3. `ComposerStyleKit/tokens.json` — the checked portable copy of those tokens.
4. `ComposerStyleKit/INTEGRATION.md` — how the app links and applies the kit (JUCE, Tracktion, command registry).
5. `ComposerStyleKit/VALIDATION.md` — recorded automatic evidence per kit revision.
6. `Specs/UI0*.md` and `Specs/D2*.md` — the task record. A spec may describe a surface that is not migrated yet; `DESIGN.md` owns the adoption state.

`PRODUCT.md` at the root owns product scope (who the app is for, MIDI-first ordering, macOS first) and defers every visual decision to this folder.

## Contents

- `ComposerStyleKit/` — importable C++/JUCE kit, portable tokens, sidecar tests, component gallery, illustrative references.
- `DESIGN.md` — the contract described above.

## Rules

- Do not use Impeccable for this project; UI design and review use the `composer-daw-ui` skill.
- Never introduce a second palette, a light-theme authority, an HTML/CSS implementation or a stock JUCE look.
- `Source/ComposerTheme.h` names roles only; no surface paints a literal colour.
- One file per concept: extend `DESIGN.md` rather than writing a parallel design document.
- Images in `ComposerStyleKit/References/` are illustrative; the C++ geometry and `DESIGN.md` outrank them.
