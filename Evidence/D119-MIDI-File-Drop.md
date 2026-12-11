# D119 — evidence

- 2026-12-11: the user reported that dragging a `.mid` onto the arrangement was refused as "not an audio file".
  Interview: parts land like audio; ask the user what project data to import; one track per file track and
  channel. Spec and dialog mockup approved in chat.
- 2026-12-11: `cmake --build build --parallel 4`, then `ctest --test-dir build -j4 -LE "needs-"`: 70/70 passed.
  `ProjectSessionTests --audio-editing-ui <dir>` produced `UI/Library/snapshots/midi-drop.png` and
  `midi-drop-dialog.png`, matching the approved mockup.
- Then pending: manual Finder drag in the app; CI.
- 2026-12-11, user feedback: a multitrack file (53 note tracks) was refused for one overlapping note
  ("funziona ma quando importo un .mid multitraccia mi da errore"). Overlaps are now separated and reported.
- 2026-12-11: `ctest --test-dir build -j4 -LE "needs-"` 70/70 after the overlap fix (one earlier parallel run had
  `AudioProcessUI` fail once; it passed three times alone and in the next full run).
- 2026-12-11: the user dragged the multitrack file from Finder into the app and accepted it ("ok funziona").
