# D110 — Evidence

## 2026-12-02 — Interview

Request: save a project as a template and pick it when creating a project; save track presets and recall them
from the right browser, the right-click menu or the track-creation "+"; every action in Commands and over MCP.

Found in the code: track presets already exist (D94: save from context menu and inspector, Browser Tracks
segment, drag and double-click); the MCP layer only reaches the save command through `run_command`. No project
templates: New and the D98 chooser always create an empty session.

Answers: content chosen at save ("Include parts"); chooser + File › New from Template + default template + Cmd-N
dialog, combined as "dialog with the default preselected"; library like the presets; audio copied into the
template; recall submenu by category in the "+" and empty-space menus only, not on a track's context menu;
templates can be edited in place.

## 2026-12-02 — Spec approved

User: "Approvo ma non partire con implementazione". Implementation not started; mockup pending.

## 2026-12-02 — Implementation

User: "Implementa D110". Built: `ProjectTemplates.h` (library), `ProjectSessionTemplates.cpp` (save with and
without parts, work copy, default, template documents), `MainComponentTemplates.cpp` (panels, menus, dialogs,
library actions, track preset menu), the chooser's Templates segment and purposes, six registry commands (537 → 543),
seven tool-layer tools and `ToolLayer::newDocumentRunner`.

Checks: `ProjectSessionTests --templates` (session round trips, clashes, default, edit in place, the seven tools, refused
confirmations) and `TemplateUIChecks` inside the default ProjectSession run (panels, Cmd-N, Escape, Edit, menus, dialog,
missing default, preset submenu). Snapshots written to `/tmp/d110-chooser-templates.png` and `/tmp/d110-save-dialog.png`.
Difference from the mockup: Include parts is a two-item choice, not a checkbox (the kit dialog has none).
Not done: GUI acceptance by hand, comparison with the approved boards, CI on the pull request.

## 2026-12-02 — Mockup approved

Claude Design canvas https://claude.ai/artifact/AEz5toWviPFUykjMZVBp8M, six boards (chooser Templates, Cmd-N
panel, Save as Template dialog, File menu, "+" preset submenu, template editing). Track count left out of the
details (the D97 reader cannot count tracks). User: "Approvo ma non implementare ancora".
- 2026-12-02: the composer tested it in the running app and confirmed it; CI on the pull request still open.
