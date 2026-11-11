# E01 — Tracktion Engine feasibility

Status: DONE — 2026-10-24. Technical evaluation; distribution licensing remains open.

## Scope

Evaluate JUCE + Tracktion before extending the custom engine. Use the isolated `Research/TracktionProbe` to verify two MIDI clips, one audio clip, note editing with undo/redo, save/reopen with original media preserved, timed MIDI playback events and offline audio rendering.

## Evidence and constraints

- Debug build and TracktionFeasibility passed with Tracktion 3.5.0 and its matched JUCE 9.0.5. Main-build MidiEditing also passed (1/1).
- The local JUCE 9.0.3 pairing failed at `LookAndFeel::createAlertWindowForOptions`. Neither dependency sources nor the global JUCE checkout were patched.
- Two MIDI parts, note editing/history, audio media resolution before and after save, timed MIDI events and offline rendering were verified.
- Before the first save, use `SourceFileReference::PathStyle::alwaysAbsolute`: automatic relative resolution treats the nonexistent Edit file as a directory.
- Reproducible revisions and procedure: [Tracktion probe](../Research/TracktionProbe/README.md).

Hardware playback, usability, Windows and licensing were not verified by this evaluation.
