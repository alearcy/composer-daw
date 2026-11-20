# Technical debt

Improvements that are known, worth doing and safe to postpone. This is not a plan: `TASKS.md` stays the only
ordered plan, and nothing here is scheduled. An entry is reviewed at the end of the project (or earlier, if it
starts to hurt); when it is taken up it becomes a task in `TASKS.md` and its entry is removed here.

One entry per item, newest first: what is slow or weak, what was measured, why it was postponed, where to start.

## Audible real-time render capture (D80, 2026-11-19)

- **What**: D80's Real time mode is Tracktion's paced render: it runs at play speed but is not heard. Capturing
  the live output while it plays (hear the render, Stop, one pass for every source) is not built.
- **Measured**: nothing; the app hosts no external hardware instruments or inserts, which is what an audible
  capture would mainly serve.
- **Why postponed**: the composer chose Tracktion's paced render (2026-11-19, "1× di Tracktion"); a capture needs
  a tap per chosen channel inside the live graph, a disk queue with overflow reporting (as D106) and PDC care.
- **Where to start**: a pass-through tap plugin appended to each chosen channel's plugin list and the master's,
  feeding `recording::Queue` (`Source/AudioRecordQueue.h`) through its write function; play the range with the
  transport and stop at range end plus tail.

## Opening a project with ARA parts is slow (D87, 2026-11-14)

- **What**: a project with Melodyne parts takes seconds to open; the composer waits behind the loading screen.
- **Measured**: `Examples/Audio.composer` (three ARA parts of 47–236 s, a 6 MB ARA archive) opens in 7.4 s
  headless in a Debug build; 7.0 s of it is inside Tracktion's Edit load while Melodyne restores its document.
  The samples are in Melodyne's own code; no part is re-analysed.
- **Why postponed**: the time is the plugin's restore, not ours, and removing it means changing when Tracktion
  sets ARA up, which is not possible without patching Tracktion.
- **Where to start**: measure a Release build first. Then look at restoring the ARA document after the project
  is shown (parts play their original file until their plugin is ready, as an unavailable plugin does today),
  at one plugin instance per document instead of one per part, and at the size of the archive saved with
  rendered parts (a rendered part keeps its own copy of the plugin's edits).
