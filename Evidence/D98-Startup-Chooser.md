# D98 — Choose a recent session at launch · evidence

[Specification](../Specs/D98-Startup-Chooser.md)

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
