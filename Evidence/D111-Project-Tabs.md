# D111 — Project tabs: evidence

History for [the spec](../Specs/D111-Project-Tabs.md).

## 2026-12-03 — implementation

Branch `d111-project-tabs`, stacked on `d85-dawproject` (alearcy#23, not merged).

Checks run locally:

- `cmake --build build-tracktion-matched -j 10`: passes.
- `ctest`: 66/66 passed, including the `needs-*` tests and the new `ProjectTabs`.
- Tab row snapshot from the real component, [project-tabs.png](../UI/Library/snapshots/project-tabs.png), compared
  with the mockup: row height, front tab with accent edge, flat background tab with its shortcut and `+` match.
  Not covered by the snapshot: unsaved dot, recording, loading, hover close, overflow, quit dialog.

Changed behaviour: D05's refusal to paste an audio part into another project is replaced by the media copy.

Where the implementation differs from the spec wording, for the composer to confirm:

- The app has no note copy and paste; only controller points were a note-editor clipboard, now application-wide.
- One MCP server serves whichever tab is in front. Monitor FX belongs to the application.
- Media copy on paste runs on the message thread.
- Automation pasted into another project finds its tracks by name.
- After one recovery copy opens, the remaining ones are offered in a new tab.
- Escape on a tab opened for New… closes it.
- The assistant's "new project" opens a new tab; its confirmation no longer warns about replacing.
- A template, even an empty-looking one, is never treated as the replaceable empty session.

Open: GUI gestures, listening, CI on the pull request.

## 2026-12-03 — composer feedback

"The project creation page stays as tab 1." The launch session did not count as empty: playback allocation adds
the input devices to the undo history after launch. The check no longer looks at the history; the `ProjectTabs`
test now opens a project from the launch chooser after playback has settled.

Second round: "+ should open on the recent sessions, not the templates" and "the creation tab cannot be closed
from its ✕, only from 'Cancel Esc'; just 'Cancel'". Done: `+` is the New project tab command (startup chooser on
Recent), chooser tabs close from ✕ and ⌘W, and the panel button reads Cancel.

## 2026-12-03 — acceptance

Merged into `main` as `d38bcca` without a pull request, at the composer's request. CI on that commit (run
47123686823) passed on the third attempt; the first two never got a macOS runner. The composer then answered yes to
closing D111 after being asked whether the GUI and listening checks had been done in the app. The differences listed
above are now written into the spec.
