# D03 — Project and arrangement

Status: DONE — 2026-10-24, for the MIDI project/arrangement scope.
Depends on D02. User authorized continuation; outstanding D02 checks remain separate.

## Scope

MIDI tracks/clips, movement, duplication and arrangement; versioned atomic project save/open; Standard MIDI File import/export. Acceptance: write at least two parts, save, reopen and export without altering notes/timing.

## Implementation and compatibility

ProjectSession extends its single Tracktion Edit and history. Arrangement provides a scrollable timeline, active piano-roll part, numeric track/start controls, creation, independent duplication and deletion. Drag previews commit on release; numeric movement is the accessible alternative. The last part cannot be deleted. Selection recovers after undo/redo/deletion; validation precedes transactions and enforces Tracktion time limits.

`.composer` schema 2 preserves schema-1 reading and atomic replacement. Failed/future opens preserve the current session/file; failed saves preserve the prior document. Saving schema 1 upgrades it to 2; the old D02 app cannot read schema 2. MidiClip and dependency/global JUCE sources were unchanged.

MIDI import creates a new project behind unsaved-change protection. It separates track/channel combinations and preserves notes, controllers, SysEx, track names and tempo changes. Export is atomic SMF format 1 at 9600 PPQ, with absolute clip positions. MIDI loses clip boundaries and may round by half a tick; `.composer` preserves the full structure.

Supported: SMF 0/1 PPQ, 20–300 BPM, and — since [D43](D43-Meter-Track.md) on 2026-10-28 — any time signature and any sequence of meter changes, imported onto the document's meter map and exported where each change sits. Rejected: SMPTE, format 2, missing note-offs, ambiguous same-pitch/channel overlaps within a track and notes shorter than a representable tick. Text metadata other than track names is not imported. Ambiguous export fails without writing.

## Evidence

- Build: ComposerDAWApp and ProjectSessionTests, Debug macOS arm64, Tracktion 3.5.0 / local JUCE 9.0.5.
- Automatic: MidiEditing, ProjectSession and TracktionFeasibility passed (3/3). Tests cover two parts, same-track/cross-track movement, gesture history, selection after deletion, independent copies, limits, multitrack reopen, legacy/future schema, absolute MIDI timing/velocity, channels/sustain, tempo changes and I/O/import/export failures without data loss.
- GUI via CUA: final launch, track/part creation and notes, part selection, numeric start 1→17, undo/redo, duplication at quarter 33, copy deletion, save/reopen and MIDI export/reimport as unsaved. Fixed same-track movement rejection and export clip offset, with regression coverage.
- Delivered examples: [project](../Examples/Arrangement-D03.composer), [MIDI](../Examples/Arrangement-D03.mid): two tracks, two parts at quarters 1/17, seven notes. Independent MIDI-byte/XML comparison matched 7/7 notes for track/channel/pitch/absolute start/duration/velocity. An accidental simulated micro-note was separated from a same-pitch note while preserving all seven notes.
- Visual: ship at 1240×852 only; `.impeccable/review/d03-desktop.png`. Existing palette/hierarchy retained. DESIGN and its sidecar remain historical D02 references. Impeccable lacked a native macOS catalog entry; no web/iOS conversion was made. Promotional comp/code preference remained unset.
- Graphify: location aid only; self-loop/collapsed-relationship diagnostics in `graphify-out/GRAPH_HEALTH.txt`.

## Limits

Clip dragging automation was inconclusive (`noWindowsAvailable` in fullscreen); numeric movement was verified. Manual dragging, D02 marquee, minimum window, VoiceOver and musical usability remained open at delivery. Listening, real timing, hardware routing, Release/distribution and Windows were not verified by D03. Procedure: [TEST_GUI](../TEST_GUI.md).
