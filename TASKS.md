## TODO

The single ordered plan: take the first line of the first incomplete wave, spec it, implement it, stop.
A line becomes a link once its specification exists in `Specs/`; when the task is done its line is removed.
A spec in `Specs/` that this list does not link is done.

**Process** — development cost and verification; no change to the app's behaviour
Done.

**0 Reliability.** Done.

**1 Foundations.** PDC first: it gates the mixer, sidechain, freeze, bounce and render. Done.

**2 Editing surface.**

**3 Arrangement and track state.** Done.

**4 Mixer and routing.** Done.

**5 Automation.** Done.

**UI pass.** Done.

**Templates and presets.** Done.

**6 Recording and takes.** Done.

**7 Chords and composition.** Done.

**7b MIDI functions.** Done.

**7c Inspector.** Done.

**8 Audio** — needs its own `UI/` pass before implementation

**9 Render and resources.** Done.

**10 Scale and instrument host** — fluid at 100 tracks, usable up to Tracktion's 400; a small VE Pro inside Clef.
If Tracktion cannot support the host model, stop and decide with the composer; the fallback is classic: a MIDI
track whose output plays an instrument loaded on another track, on a chosen MIDI channel.
- [E08 — Probe: load test with many virtual instruments](Specs/E08-Load-Test.md)
- F07 — Selection, edits, undo and tab switches without a full playback graph rebuild (found by E08: 0.3–0.7 s at 100 tracks, 1–3 s at 250)
- F08 — Window refresh without the per-track freeze check over every track, and one arrangement refresh instead of two (found by E08: 12 ms at 100 tracks, 1.1 s at 380)
- D114 — Instrument host per project: multi-output instruments and multi-timbral MIDI (port and channel per track)
- E04 — Probe: one plugin instance shared by projects in several tabs
- D84 — Instrument host shared across projects; automation stays per project, the project keeps a copy of the host's state

**11 Stems and notation**
- D116 — BWF timecode in rendered stems, so Digital Performer places them on import
- E06 — Probe: display quantisation and MusicXML export
- D117 — MusicXML export: multi-instrument score, transposing instruments, a notation-only dynamics lane, articulations from expression maps
- D86 — Score / notation view

**12 Picture**
- E09 — Probe: video playback in sync with the transport
- D118 — Video track

**13 Plugin hosting**
- E03 — Probe: out-of-process plugin hosting
- [D09 — CLAP instruments](Specs/D09-CLAP-Instruments.md) — deferred until a hosting adapter exists

**Nice to have** — not in the first release
- D64 — MPE with per-note automation
- D107 — Groove: extract from audio or MIDI, apply to MIDI and audio, a groove library across projects (split from D73)
- E07 — Probe: whisper.cpp word timestamps on sung vocals, local model
- D95 — Lyric lane: words extracted from a vocal clip, edges snapped to transients, a word selects its range for editing

Working rules for this list:

- One project schema bump for the time axis (D42/D44/D45/D53/D90) and one for automation and
  performance (D61–D66, D76, D54). Never one per task.
- Every new user action goes through the command registry, the Actions list, Commands search and an
  assignable keystroke (D17).
- Audio surfaces and the mixer are designed in `UI/` before they are implemented.
- A backlog item extends, never restates, the DONE spec it builds on; its spec names that predecessor.

## First-version acceptance

Compose and revise parts in the piano roll, arrange them with audio, listen through MIDI/audio routing,
and save/reopen without losing work. Automated checks, GUI use, listening and real timing remain
separate evidence.

Priority confirmed 2026-10-24: make MIDI reliable first. Tracks are hybrid (MIDI and audio on the same
track); host external VST3, AU and CLAP instruments with configurable audio output. Audio editing comes
last. Complete one task and stop before starting the next. UI authority is
[UI/Library](UI/Library/README.md).

## Where evidence lives

Dates, commands, results, limits, feedback and follow-ups of a task are recorded in `Evidence/`, in the
file with the same name as its specification. Read it only when the history is needed. It is not a planning
document; the specification holds only the current truth. This file holds the order and the acceptance criterion only, so nothing has to be read
twice.
