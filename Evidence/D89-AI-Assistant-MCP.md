# D89 — Evidence

## 2026-11-30 — P04 interview

Answers from the composer:

- Scope: run registry commands, read state, write musical content, mixer and automation, create and edit FX
  racks, create tracks and folders, bounce and render.
- Transport: "choose the right thing, thinking the app may one day run on Linux and Windows" → stdio bridge
  plus loopback TCP with token.
- Safety: off by default; one undo per call; confirmation for destructive actions; when file access is
  needed, the AI asks.
- The AI works with an imported API key: in-app chat plus external MCP, one tool layer.
- Providers: Anthropic and OpenAI-compatible.
- Key storage: system credential store.
- Acceptance scenario accepted: import key; in chat create a folder with three string tracks, write a
  progression and melody, add an FX rack, bounce; everything undoable.

## 2026-11-30 — Approval

The composer approved the spec as written.

## 2026-11-30 — Mockup

Claude Design canvas https://claude.ai/artifact/RsfMqn83EmDLW6Qzy4vFk1 (4 boards: drawer during a turn,
confirmations, Settings › Assistant, drawer states). Two additions proposed with it and approved: MCP
client calls listed in the drawer; one key per provider. The composer: "Approvo tutto".

## 2026-11-30 — Undo granularity

The composer: "Solo per chiamata". No grouped undo per chat turn.

## 2026-11-30 — Implementation

Code: `Source/ToolLayer.*` (shared tools), `Source/McpServer.*`, `Source/McpWire.h`, `Tools/clef-mcp.cpp`,
`Source/Assistant.*`, `Source/AssistantProviders.*`, `Source/AssistantPanel.*`, `Source/CredentialStore.*`,
`Source/MainComponentAssistant.cpp`; `ProjectSession::runUndoStep` groups a call's transactions into one step.

Checks (Debug, macOS): full `ctest -j 4` in `build-tracktion-matched`, 63/63 passed. The new `Assistant` test
covers the tool layer, undo per call, refusals, the MCP server through the real `clef-mcp` (handshake, list,
call, wrong token, server off, endpoint file mode 0600), both adapters on recorded responses, Retry and Stop.
Existing checks updated: 536 registered actions, the Assistant Settings category.

Real-component snapshot `UI/Library/snapshots/assistant.png` compared with the mockup. Differences left: the
Model button's text is centred (mockup: left), and expanded details are not monospaced.

Not done: manual acceptance 1–7 (own API key, Keychain, live providers, Claude Code through `clef-mcp`, GUI
gestures in the running app).

Limits: bounce files
go to the project's `Audio/` folder, so its question offers no Change….

## 2026-11-30 — Feedback: instruments and the undo assertion

The composer asked that the AI can load instruments, and that the `juce_UndoManager.cpp` assertion be fixed.

- Added `load_instrument`; its insertion is one `AI: load instrument` step, also when the plugin loads
  asynchronously. Replacing an instrument asks first.
- Fader, pan, width and lane reset: the old actions set the parameter from inside undo, and Tracktion writes
  that value into the plugin state through the same undo manager, so JUCE refused the write and asserted.
  `Source/ParameterAction.h` now brackets the change and writes nothing from inside undo or redo.

Checks after these changes (Debug, macOS): `ctest -j 4`, 63/63 passed in nine consecutive runs. One earlier run
had `ProjectSession` fail; its message was not captured and it passed alone and in every later run. The
`Assistant` test now runs without any JUCE assertion. Asynchronous (AU) instrument loading and cancelling are
not covered by a test.

## 2026-11-30 — CI failure: one Undo reverted too much

CI on alearcy/composer-daw#18 failed `Assistant` ("width follows too"); the same flags (`-O1`) reproduced it
locally in four runs of five. A step is recognised by the time of its top transaction, which JUCE stamps to the
millisecond: a new change made within the same millisecond as an undone AI step was taken for it. This was a
real bug, and a likely cause of the uncaptured failure noted above. `runUndoStep` now waits for a new
millisecond on both sides. After the fix: `Assistant` passed 30 of 30 with CI's flags.

## 2026-11-30 — Drawer switching fix, merge and manual acceptance

- Feedback: after Browser then Assistant, Browser did nothing. The Assistant focuses its message field, and the
  commands behind the Browser, playlist, EDITOR, MIXER and FX RACKS buttons were unavailable in a text field.
  Fixed, with checks in `Tests/BrowserChecks.h`. The channel strip button keeps the limit (composer's choice).
- CI then failed `ProjectSession` ("Fit width lights its button"): a posted click with a fixed 20 ms wait. The
  two D91 checks now click synchronously.
- alearcy/composer-daw#18 merged into `main` (`bf0230f`) with CI green on `ca3baf9`.
- Manual acceptance: the composer reports, in Italian, "I ran all the tests and it works". This is the
  composer's report; the steps were not observed here.
