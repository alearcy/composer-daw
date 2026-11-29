# F03 — Window, session and transport polish · evidence

[Specification](../Specs/F03-Window-Session-Transport-Polish.md)

## Validation

Evidence categories are recorded separately.

**Build.** `cmake --build build-tracktion-matched -j 6` passed with the local Tracktion/JUCE pairing,
no errors and no new warnings (the two JUCE deprecation warnings in `App.cpp` were fixed by using the
`Point<float>`/`userBounds` overloads).

**Automated.** `ctest --test-dir build-tracktion-matched --output-on-failure` passed 4/4. The new
`Tests/DocumentViewChecks.h` runs inside `ProjectSessionTests` and covers:

- save → reopen restores the editor panel (open, 612 px), the selected part and its track by
  `EditItemID`, and the play-start mode; the reopened document is clean and has no undo history;
  toggling the view state never dirties the document; a new composition returns to the defaults;
- a saved project stays clean through a Stop, a plugin flush, a real channel stage saved to disk, and
the running `MainComponent` timer: the same check **fails with the previous `isModified()`**
expression, which reproduces the composer's save-then-quit prompt and proves this fix;
- “last start” replays from the anchored start, “resume” continues from the stop position, and a
  locate clears the anchor (asserted on the transport position immediately after Play, so the check
  does not depend on the audio clock; it reports SKIPPED when the machine's clock does not advance);
- the play caret sits at the right edge of Play inside the transport row at 16 × 28, its menu
  projects exactly the two registry rows with live shortcuts and the active mode ticked, both rows
  are discovered by Commands search, and switching the mode never dirties the document;
- a Stop press while stopped returns the transport to beat 0 and leaves musical history clean;
- a plugin-window key without Command/Control/Option dispatches a registry command (loop on/off),
  while platform combinations and a text context are refused.
`Tests/ControllerLaneChecks.h` and `Tests/CommandChecks.h` were updated for the restored selection and
the two appended command IDs (88 → 90).

**GUI launch (native, rebuilt app).** The app opened from
`build-tracktion-matched/ComposerDAWApp_artefacts/Debug/Composer DAW.app`. Window bounds read back as
`(0, 30) 2560 × 1348` on a 2560 × 1440 display, i.e. the full usable area below the macOS menu bar and
above the Dock, with the native title bar and no fullscreen space. The transport showed
back-to-start, play, the caret, stop, record, loop and metronome; clicking the caret opened the
**Play starts** menu with *Play starts at the playhead* ticked and *Play starts at the last start*
below it, both showing their shortcuts. A new unmodified document quit cleanly on ⌘Q with no save
prompt.

**Not verified by automation.** The plugin-window floating level and key forwarding need a native
plugin window; the GUI save-then-quit gesture, the editor reopen in the app, the first-Stop-press
behaviour while playing, and listening are the composer's. Synthetic keystrokes through
System Events did not reach the app's text fields in this session, so the in-app save flow was not
driven end-to-end here.

**Manual acceptance.** Listening and physical timing are not affected by this task and stay under the
existing D04/D10 evidence.
