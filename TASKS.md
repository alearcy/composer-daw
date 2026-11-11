## TODO

The single ordered plan: take the first line of the first incomplete wave, spec it, implement it, stop.
A line becomes a link once its specification exists in `Specs/`; when the task is done its line is removed.
A spec in `Specs/` that this list does not link is done.

**0 Fixes.** Done.

**1 Foundations.** PDC first: it gates the mixer, sidechain, freeze, bounce and render. Done.

**2 Editing surface.** Done.

**3 Arrangement and track state.** Done.

**4 Mixer and routing.** Done.

**5 Automation.** Done.

**UI pass** — before the next feature
- [UI10 — Component library, kit consolidation and layout fixes](Specs/UI10-Component-Library.md) — library, board, kit, channel strip, track header, Sections menu

**6 Recording and takes**
- D67 — Automatic monitoring on arm or select

**7 Chords and composition**
- [D06 — Chords and composition](Specs/D06-Chords.md) — needs the workflow interview
- D68 — Split a chord into one track per note
- D69 — Scale-constrained pitch quantisation

**Checkpoint 2 — [D10](Specs/D10-MIDI-Acceptance.md)** second pass, after automation, takes and chords.

**8 Audio** — needs its own `UI/` pass before implementation
- [D05 — Audio editing](Specs/D05-Audio-Editing.md) — import, waveform, move, split, trim
- [D100 — MIDI tracks and audio tracks](Specs/D100-MIDI-And-Audio-Tracks.md) — two kinds; audio parts play beside the instrument on MIDI tracks; spec and mockup approved
- D70 — Fades and crossfades: edge drag, modifier curve, equal gain/power
- D71 — Part-edge time stretch for MIDI and audio
- D72 — Strip silence, normalise, reverse
- E02 — Probe: ARA 2 through Tracktion (`TRACKTION_ENABLE_ARA` + ARA SDK) with Melodyne
- D87 — ARA 2 support: Melodyne pitch correction, ARA alignment tools (replaces an in-house pitch editor)
- D73 — Audio quantise and groove extraction/apply
- D75 — Audio stretch algorithms
- D76 — Audio takes and playlists with crossfaded comping
- D77 — Gain-trim automation with live waveform resizing
- D78 — Global pitch/key change on the timeline
- D79 — Glue tool: MIDI to MIDI, audio to bounce, hybrid asks

**9 Render and resources**
- D80 — Render/mixdown with stems, Monitor FX excluded
- D81 — Freeze and unfreeze a MIDI track
- D82 — Bounce in place: overwrite the part or a new track
- D83 — Disable a track so its instruments unload and load on enable
- E04 — Probe: shared plugin instances across documents
- D84 — Virtual rack shared across projects

**10 Interop, notation, infrastructure** — each needs its probe first
- E05 — Probe: DAWproject coverage
- D85 — DAWproject import/export
- E06 — Probe: notation scope
- D86 — Score / notation view
- E03 — Probe: out-of-process plugin hosting
- [D88 — Plugin quarantine and sandboxing](Specs/D88-Plugin-Sandboxing.md) — in-process quarantine implemented 2026-11-12; GUI check by hand still open. Isolated hosting excluded
- [D09 — CLAP instruments](Specs/D09-CLAP-Instruments.md) — deferred until a hosting adapter exists

**Nice to have** — not in the first release
- D64 — MPE with per-note automation
- D89 — AI/MCP command server driving the DAW
- E07 — Probe: whisper.cpp word timestamps on sung vocals, local model
- D95 — Lyric lane: words extracted from a vocal clip, edges snapped to transients, a word selects its range for editing

Working rules for this list:

- One `.composer` schema bump for the time axis (D42/D44/D45/D53/D90) and one for automation and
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

Dates, commands, results, limits and follow-ups are recorded in the specification of the task that
produced them. This file holds the order and the acceptance criterion only, so nothing has to be read
twice.
