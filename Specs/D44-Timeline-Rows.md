# D44 — Timeline rows: bars, time, timecode, samples

## Status

Implemented and accepted by the composer 2026-10-29. Specified the same day from the composer interview. Builds on [D43](D43-Meter-Track.md) (bar grid and
ruler) and [D42](D42-Tempo-Track.md) (tempo map that converts beats to time).

## Scope

1. **Four ruler rows.** *Bars* (bar.beat.tick, the existing D43 row), *Time* (`h:mm:ss.mmm`),
   *Timecode* (`hh:mm:ss:ff`, `;` before the frames for drop-frame) and *Samples*. All rows follow
   the tempo map, so a tempo change moves time labels against bar labels.
2. **Stacked and toggleable.** Any combination of rows is shown at once, in the fixed order Bars,
   Timecode, Time, Samples. At least one row stays on: turning off the last one is refused. The
   bars row keeps its current height; each extra row is 16 pixels. Label spacing adapts to the zoom
   so labels never overlap.
3. **Both surfaces, one configuration.** The arrangement ruler and the piano-roll ruler show the
   same rows.
4. **Click any row to locate.** A click or drag in any row moves the playhead exactly as the bars
   row does today.
5. **Timecode settings.** `command::timecodeSettings` ("Timecode settings…") opens a project
   dialog with the frame rate (23.976, 24, 25, 29.97 NDF/DF, 30, 50, 59.94 NDF/DF, 60, the
   Pro Tools/Cubase set without 30 DF) and the start timecode (default 25 fps from `00:00:00:00`,
   wraps at 24 hours). The start only shifts the Timecode row: Time and
   Samples are elapsed time from project zero. A change is one undo step.
6. **Transport readout.** Two position fields, primary and secondary. The primary replaces the old
   quarter field and stays editable: Return seeks to a position typed in its own format. Its format
   chip, and the read-only secondary itself, open a menu of the four formats. Defaults: Bars, Time.
7. **Saved per project.** Rows, the two transport formats, frame rate and start timecode reopen
   with the document. A new project shows the Bars row only.
8. **Commands.** In the registry, category View, no default keystroke, listed in the Actions list,
   Commands search and the keybinding editor: `toggleRulerBars`, `toggleRulerTimecode`,
   `toggleRulerTime`, `toggleRulerSamples` (ticked when the row is on) and `timecodeSettings`.
   Right-clicking any ruler row shows the four ticked row entries and *Timecode settings…*; on the
   arrangement bars row the D43 time-signature entries stay in the same menu.

Out of scope: MTC/LTC sync or chase, a video track, feet+frames, separate row sets per surface.

## Design decisions

- **Own timecode arithmetic.** Tracktion's `TimecodeDisplayFormat` has no 23.976 or 29.97 DF, and
  `Edit::timecodeOffset` is the MIDI-timecode sync offset, so neither is reused. A pure
  `Source/Timecode.h` converts seconds to and from the four formats, including drop-frame.
- **Samples use the running device rate**; with no open device the row shows the previous rate,
  44.1 kHz before any device opened.
- **Persistence without a schema bump.** Properties on the edit state; an older `.composer` simply
  opens with the defaults. Frame rate and start go through the edit's undo manager; rows and
  transport formats are view state, as looping already is.

- **Reviewed against Pro Tools, Cubase/Nuendo and Logic** (2026-10-29): `;` drop-frame separator,
  floored frames, 24-hour wrap, offset on Timecode only and a `00:00:00:00` default start are
  standard. Added 50/59.94/60 for HD TV masters (59.94 DF drops 4 labels a minute). Default 25 fps
  (European market, composer's choice); the transport keeps Bars + Time by the composer's choice.

## Acceptance

- Unit: drop-frame round trips (`00:00:59;29` → `00:01:00;02`, `00:10:00;00` kept), 23.976 and
  NDF frame counts, start offset and 24-hour wrap, sample positions at 44.1 and 48 kHz, label step
  choice per zoom, last-row refusal.
- Save/reopen keeps rows, transport formats, rate and start; undo restores rate and start.
- GUI: rows toggle from menu and Commands search in both rulers; locate from each row; transport
  fields switch format.

## Evidence

- Code: `Source/Timecode.h` (pure arithmetic, drop-frame, label steps), `Source/TimelineRows.h`
  (shared row painter), session API in `ProjectSession`, rulers in `Arrangement.cpp` / `PianoRoll.cpp`
  (ruler height now grows per row, also in `TempoLane`), transport and menus in `MainComponent.cpp`,
  commands in `MainCommands.cpp`.
- Automatic, 2026-10-29: `rtk cmake --build build-tracktion-matched --parallel 6` succeeded;
  `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` → **5/5 passed**, with
  `Tests/TimecodeChecks.h` (arithmetic incl. 29.97/59.94 DF, session, save/reopen, undo, commands,
  ruler menu ticks); rerun 5/5 after the frame-rate review.
- Offscreen render (not committed) of the arrangement with all four rows at 29.97 DF from
  `00:59:58;00`: rows stack, captions sit in the header column, timecode marks land on round labels.
- GUI launch and gestures, 2026-10-29: verified by the composer ("verified and works").
- Listening, hardware: **not verified**.
