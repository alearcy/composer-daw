---
name: Export MusicXML
kind: view
source: [Source/MusicXmlExportView.h, Source/MainComponentDocument.cpp]
snapshot: snapshots/musicxml-export.png
---

# Export MusicXML

D117. A kit [dialog](../components/dialog.md) with its own body, opened by **Export MusicXML** (File menu).

- Header row in 11-px uppercase `secondary`: Track, Staff, Slurs from legato.
- One 28-px row per MIDI track with notes on `canvas`, `divider` rules, at most 8 rows before it scrolls: include
  checkbox, name (`secondary` when unticked), clef and transposition, slur checkbox (disabled when unticked and on a
  grand staff).
- Range: a kit combo box, Whole project or Loop range (only with one), each naming its bars.
- Buttons: Cancel and **Export…**, which opens the native save panel.
