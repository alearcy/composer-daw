# UI

Everything about how Composer DAW looks and how its controls behave lives in this folder.

- [`Library/`](Library/README.md) — **the UI authority**: foundations, one file per component and per
  view, written for any AI model or human. Start there.
- `ComposerStyleKit/` — the importable C++/JUCE kit that paints the library: `Source/ComposerStyle.h/.cpp`
  (rendering authority for exact values), `tokens.json` (portable tokens, checked against the C++),
  `INTEGRATION.md`, `VALIDATION.md` (recorded evidence per kit revision), the native gallery and tests.
- `Mockups/` — approved local mockups referenced by specs; illustrative, never authority.

`UI/DESIGN.md` and the root `PRODUCT.md` were retired on 2026-11-11 (UI10); their content lives in the
library. Do not recreate them or add another design document. Do not use Impeccable or `.impeccable/`.
