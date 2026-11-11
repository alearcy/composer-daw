# D98 — Choose a recent session at launch

## Status

Requested 2026-11-10; interview answered 2026-11-10; mockup approved by the user 2026-11-10 ("approvato"): board
"Startup · choose a session" of [Settings and Startup Loading](https://claude.ai/artifact/Hq7LePESbpfweCnZLE7aFC),
with the review comments applied (secondary buttons bottom right, Open on the selected row).
Extends [D97](D97-Startup-Session.md) (remember, loading screen, crash guard) and [D96](D96-Settings-Window.md)
(its Startup page).

## Requirement

1. **Recent sessions.** The ten documents opened or saved last are remembered per computer, newest first, each with
   the time it was last opened or saved. Opening or saving one moves it to the top. The D97 last document is the
   first entry; a computer that only has the D97 value starts with that one entry.
2. **Startup setting.** Settings › Startup holds one three-segment choice: **Show chooser** (the default),
   **Reopen last**, **Start empty**. A stored D97 switch is read once: off becomes Start empty; on, which was D97's
   default and cannot be told apart from it, takes the new default, Show chooser.
3. **Chooser.** With Show chooser, launch opens an empty session and covers the window with the chooser:
   - left, "Recent sessions": each row shows name, path and date; the selected row carries **Open ↩** instead of
     its date, and a × that removes the entry from the list (never the file). A file that no longer exists is
     greyed, reads "(Not found)", has no Open and can only be removed;
   - right, the selected session: name, path, "Opened <date>" and its active plugins, read from the file with
     the D97 reader without loading anything (twelve rows, then "… and N more");
   - bottom right: **Audio/MIDI settings…** (opens Settings on its Audio page, the chooser stays behind),
     **Open…** and **New session**, with their live bindings.
   - ↑ ↓ select, Return or double-click opens, Delete or Backspace removes the entry. No recents: the list reads
     "No recent sessions" and New session has focus.
4. **Opening** an entry hands over to the D97 loading screen ("Opening session"), with the D97 crash mark. A
   failure opens an empty session with the reason on the status line and the chooser comes back. Open… or File ›
   Open Recent close the chooser once a document is open; New session closes it on the empty session.
5. **Crash guard.** The mark now names the document being loaded. With Reopen last the D97 rule holds. With Show
   chooser the crashed session is listed but not preselected, and the details say that the app closed while
   loading it.
6. **File › Open Recent** lists the same entries (missing ones disabled) and ends with **Clear Menu**, which asks for
   confirmation.
7. **Commands** (registry, Actions, Commands search, assignable, no default key): Open selected recent session,
   Remove recent session from list (both enabled only while the chooser shows a selection), Clear recent sessions.
   The list's Return and Delete run the same commands.

## Revision 2026-11-11

Approved by the user ("Approvato, implementa"): board "Startup · framed panel and background texture" of the same
canvas. The chooser and the D97 loading screen sit in one panel over a barely visible damask (`text` at 2 %, outlines
only, dense 60 × 79 repeat). The selected recent row takes `field`, since the panel is `surface`. The board's sweeping
loading bar is not implemented: the load blocks the message thread, so the window cannot repaint until the session
loads off it (Tracktion `EditLoader`).

Async load (requested 2026-11-11; answers: sweep only, no cancel, quitting interrupts): the loading screen opens the
session with `ProjectSession::openAsync`. The file is read and validated on the message thread, Tracktion builds the
Edit on its `EditLoader` thread (each plugin still instantiates on the message thread, one at a time), and the
message thread validates and adopts it exactly as `open` does. Meanwhile the bar sweeps, and every registry command
is unavailable (menus grey, keys inert). Quitting releases the loader handle first, which cancels the load and joins
its thread; an Edit built but not adopted is freed by the session while the engine exists. File › Open… without the
loading screen stays synchronous. The final graph build after adoption still runs on the message thread, so the bar
pauses at the very end.

## Difference from the board

The board's note mapped a stored D97 "on" to Reopen last; it maps to Show chooser instead (2026-11-10, found in the
app: the stored "on" was D97's default, and the user asked for the chooser at every launch).

The details line shows no track count: it would need the document's tracks counted without loading it, which the
D97 reader does not do. It reads "Opened <date>" only.

## Acceptance

- `Tests/ProjectSessionTests.cpp` covers the recent list (order, de-duplication, ten entries, removal, clearing,
  migration from the D97 value), the startup setting and its migration, and the named crash mark.
- `Tests/ChromeAndToolsChecks.h` covers launch in each mode, opening from the chooser through the loading screen,
  removal from the list, and the crash note; it saves a snapshot of the real chooser.
- Launch shows the chooser; picking a session opens it; File › Open Recent lists the same sessions.
