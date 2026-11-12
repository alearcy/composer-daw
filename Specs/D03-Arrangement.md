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

## Security follow-up — 2026-11-12

- MIDI import now rejects channel-message data bytes outside 0–127 immediately after JUCE decoding,
  before constructing a candidate edit or indexing the overlap detector. JUCE preserves these malformed
  bytes; the former note-off path could write outside its 128-entry stack array (CWE-787). Valid SMF 0/1,
  running status, boundary pitches/velocities, metadata and SysEx retain their existing behavior.
- `Source/DocumentXml.h` is the shared file reader for document open (synchronous/asynchronous), recent
  plugin previews and rack/track preset loading. It reads at most 64 MiB plus one overflow-detection byte,
  decodes UTF-8/BOM and UTF-16 BOMs, rejects DTD/custom declarations before invoking JUCE and bounds XML
  nesting to 256 elements. This closes recursive entity expansion (CWE-776), including the preview path.
  Ordinary escaped characters, Unicode, comments and CDATA stay supported. Custom DTDs are intentionally
  unsupported; no `.composer` schema change or dependency-source modification is needed.
- `Tests/FileImportChecks.h`, registered as CTest `FileImports`, uses raw malformed MIDI fixtures (note-on,
  note-off, channels 1/16, pitches 128/255, high-bit velocity/controller bytes), valid pitch/velocity limits
  and running status in both SMF formats. XML fixtures cover self/mutual entity cycles in four encodings,
  synchronous/asynchronous open, preview and both preset kinds; external DTD, file-size/depth bounds and
  valid Unicode/escape/comment/CDATA controls. Rejections preserve the current project and saved bytes.
- Before the fix, `rtk proxy ctest --test-dir build-tracktion-matched -R '^FileImports$' --output-on-failure`
  failed on the malformed-note regression. After the fix, it passed in the isolated source/build copy.
- An isolated AddressSanitizer check recompiled the production `Source/ProjectSession.cpp` translation unit
  with `-fsanitize=address -fno-omit-frame-pointer`, replaced that object in a copy of `libComposerSession.a`,
  linked `ProjectSessionTests` with ASan and ran `--file-imports`: passed with no ASan diagnostic. JUCE, UI
  and the other translation units were not instrumented; this is a focused boundary check, not a fully
  instrumented application run.
- The initial isolated full suite captured D67 while its tests were still being updated: 9/11 passed;
  `ProjectSession` and `Transport` failed. The security changes were integrated as narrow hunks over the
  current D67 code, preserving its changes; the final repository verification is recorded below.
- Final repository checks: `rtk proxy cmake --build build-tracktion-matched --target ComposerDAWApp
  ProjectSessionTests -j 4` and `rtk proxy cmake --build build-tracktion-matched --target TransportTests
  -j 4`: passed. `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure`: **11/11 passed**,
  including `FileImports`, `ProjectSession`, `Transport`, MIDI editing, quarantine and D63 playback.
  `rtk git diff --check`: passed. The repository-root app shortcut points at the rebuilt matched Debug app.
- Verification and bypass review were performed sequentially in the main agent, per repository policy.
  The three XML consumers use the same decoded text that was preflighted; comments/CDATA/quoted values
  cannot introduce a parsed DTD, and entity declarations are rejected in all tested encodings. MIDI
  rejection precedes candidate creation and all note-table access. No GUI, listening, physical hardware,
  Release/distribution or new repository-wide security scan was performed for these file-boundary fixes.
