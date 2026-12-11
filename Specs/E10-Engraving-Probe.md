# E10 — Probe: engraving engine for printed pages

Status: accepted by the composer 2026-12-11 (Verovio); closed when its merge into `main` has a green CI run. Gates
[D120](D120-Printed-Score.md).

## Question
Can Verovio turn the MusicXML Clef already writes ([D117](D117-MusicXML-Export.md)) into the pages D120 needs, and
can Clef show them and write a vector PDF with what it already has? The alternative is to give our time-aligned
renderer (D86) typographic spacing, system and page breaking and collision avoidance of its own.

## Result: use Verovio
Probe: `Research/EngravingProbe`, an orchestral fixture of 8 instruments and 32 bars.

- Verovio engraves brackets and braces, transposed key signatures, dynamics, hairpins, slurs, articulations,
  playing directions, chord symbols, tempo marks, rehearsal marks, tuplets, multi-bar rests and automatic pages.
- Layout and SVG take under 0.1 s, so the preview can follow the settings.
- JUCE draws the SVG pages faithfully. The same drawing through JUCE's CoreGraphics context gives a vector PDF.
- macOS's own SVG renderer draws only the texts: it is not usable.

## What D120 must do itself
- **Front matter.** Verovio ignores the size and position of MusicXML credits. Clef draws the title block, footer
  and page numbers and gives Verovio the space left.
- **Forced breaks.** Automatic mode ignores written breaks. With any forced break, Clef writes every system and
  page break (found by a first automatic pass) and uses `breaks: encoded`. Bars per system alone: write the system
  breaks and use `breaks: line`.
- **Music in running text** (the tempo's note) needs the Leipzig font registered for the process.
- **Page placement** by the page size (the SVG viewBox): `Drawable::drawWithin` scales the ink and loses the margins.
- **PDF** uses `juce::CoreGraphicsContext`, a JUCE header that is not part of its public API: a JUCE update can
  break it.

## Open
- A part shows a second clef after a multi-bar rest.
- Printing (PDF through the macOS print dialog) is not tried.
- A 5-page score PDF is about 6 MB.
- The dependency and how it ships: [D120](D120-Printed-Score.md#dependency).

## Evidence
[History and evidence](../Evidence/E10-Engraving-Probe.md).
