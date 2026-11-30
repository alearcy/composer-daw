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
