# D120 evidence

## 2026-12-11 — Verovio dependency

Debug, `build-tracktion-matched`: `ClefApp` and `EngravingTests` build; `ctest -R "^(Engraving|MusicXml|ScoreLane)$"`
passes. The bundle holds `libverovio.dylib` (9 MB) and 6.5 MB of data and licences; the library loads from the bundle
path. The app is linker-signed with no sealed resources, so `codesign --verify` on the bundle fails as it is built
today; the library's own signature verifies. Not launched, not run in CI.

## 2026-12-11 — Window, PDF and print

Debug, `build-tracktion-matched`. `ScorePrint` (`ProjectSessionTests --score-print [images]`) passes with no JUCE
assertion. A temporary stress run of 756 layouts (forced breaks on 12 bars, fixed bars per system, four papers, both
orientations, score and six parts) raised no error and no crash. The pages of the fixture's score and parts were
read from the exported PDFs. Not yet done: the window driven by hand, a real print, the composer's own project, CI.

Verovio 6.4.1 findings, handled in the code: its measure selection aborts under encoded breaks (stretches between
forced breaks are laid out as documents of their own); a multiple rest drops words, dynamics and rehearsal marks and
repeats the clef when it shares `<attributes>` with it; zero-sized text fonts trip JUCE assertions.

## 2026-12-11 — Slow preview

Reported by the composer. Debug, `build-tracktion-matched`, on a copy of `Examples/Notation.clefproject` (56
instruments, 40 full-score pages), temporary timing probe. Before: engraving 11.5–14 s, then 6–11 s on the message
thread building every page's drawing. Causes: quadratic `juce::String` search and replace on each page's SVG (about
4 s of the engraving) and all pages built when only one is shown. After (SVG cleaned on `std::string`, a page's drawing
built when first drawn): engraving 6.3 s off the message thread, first page shown about 1.3 s later. What remains is
mostly Verovio's layout and SVG output and reading the bar positions. A Release build was not measured.

Then: a change that leaves the engraving input alone (title block, footer, page numbers) redraws the texts on the
engraved pages, and a queued layout that was superseded is skipped. `Engraving`, `MusicXml`, `ScoreLane` and
`ScorePrint` pass. Not tried by hand.

## 2026-12-11 — Drawn tempo curves

Composer's screenshot: a drawn rallentando printed a metronome mark for every eighth-of-a-quarter step. Now one word
between the marks it leaves and arrives at (D117, which also governs the MusicXML export). On a copy of
`Examples/Notation.clefproject`, page 5 renders "rallentando", 78.1, 85; the document holds 18 marks, 6 rallentando
and 1 accelerando. The same page shows the system running past the bottom of the paper: not addressed.

## 2026-12-11 — Systems taller than the page

The composer asked for an automatic smaller staff, and a warning when that is not enough. The size is first found on a
two-bar trial. On a copy of `Examples/Notation.clefproject` (44 staves) the full score does not fit even at 3.6 mm
(also tried on A3, before the trial was added), so it warns. The window's message was not seen by hand.

## 2026-12-11 — Hide empty staves

Composer asked for it as a switch. Verovio condenses only with two group symbols, so two that draw nothing are written;
marks on a hidden staff vanished in the first try, hence they are carried to a playing one. On a copy of
`Examples/Notation.clefproject`: A4 portrait gives 23 pages at 3.6 mm and still warns, for the final tutti; A3 gives
17 pages at 5.0 mm and fits (3.6 s, Debug). A4 first and last pages looked at. Not driven by hand.

## 2026-12-11 — Acceptance

Composer, after trying the fixes in the app: "ok tutto testato e funziona, chiudiamo il task".
