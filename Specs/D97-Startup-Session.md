# D97 — Reopen the last session on launch, with a loading screen

## Status

Requested 2026-11-09; mockup approved by the user 2026-11-09 ("Approvo la lista statica"): board
"Startup · reopening the last session" of [Settings and Startup Loading](https://claude.ai/artifact/Hq7LePESbpfweCnZLE7aFC).
Builds on [D96](D96-Settings-Window.md) (its Startup page). A new session is empty (2026-11-09 fix: no starter
Piano track or part).
Extended by [D98](D98-Startup-Chooser.md): the switch became a three-way Startup setting whose default is the session
chooser; reopening the last session is its Reopen last choice.

## Requirement

1. **Remember.** The last document opened or saved is remembered per computer.
2. **Reopen.** On launch, when Settings › Startup "Reopen the last session on launch" is on (the default) and that
   document still exists, it is opened. Otherwise the app starts on an empty session.
3. **Loading screen.** Before the load the main window shows "Opening last session", the session name, its path and
   the active plugins that will load (instrument, inserts, rack nodes), each with its place ("Strings Hi · FX 1");
   more than twelve show the first twelve and "… and N more". Tracktion loads the session in one blocking step, so
   the list is painted once and does not tick per plugin; live per-plugin progress needs asynchronous plugin
   loading and is out of scope.
   2026-11-10 fix: the playback graph (each plugin prepared) is built inside the open, behind the screen, and nothing
   heavy follows it: a plugin's burst of parameter reports after loading (Kontakt) no longer searches every
   parameter per report, and the channel strip counts automated parameters without building their names.
4. **Failure.** An unreadable or missing document opens an empty session and the reason goes to the status line;
   the file is never written. A missing plugin behaves as it does for Open.
5. **Crash guard.** A marker is written before the automatic load and cleared after it; if the app died during the
   last automatic load, the next launch does not reopen it and says so.

## Acceptance

- `Tests/ProjectSessionTests.cpp` covers remembering the document, the setting and the plugin list read from a file.
- Launch with a saved session reopens it; with the setting off or the file gone, an empty session opens.
