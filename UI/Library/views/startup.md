---
name: Startup
kind: view
status: app-local
source: [Source/StartupChooser.h, Source/MainComponent.cpp (StartupLoadingView)]
components: [list-row, text-button]
snapshot: pending
---

# Startup (D97, D98)

- **Chooser** on `canvas`: a 760-pixel centred column, "Composer DAW" 20 bold; "Recent sessions"
  (440 wide, caption 13) of 44-pixel rows (name 14, path 12 `secondary`, date 12 `secondary`; the
  selected row `panel` with the selection edge, its date replaced by a `peacock` **Open ↩** and a
  close glyph; missing files `disabled` "(Not found)"); right of it the selected session's details
  and plugins; bottom right `field` buttons Audio/MIDI settings…, Open…, New session with live
  bindings.
- **Loading** on `canvas`: a 440-pixel column, "Opening last session" 13, the name 20 bold, the path
  13, a static `accent` band at 35 %, active plugins at 14 in 26-pixel rows (place at 12
  `secondary`), at most twelve then "… and N more".
