# D80 — Render: mixdown and stems, Monitor FX excluded

Status: DONE 2026-11-20. Automated checks pass; GUI, listening and stem import confirmed by the composer (acceptance 3 and 4, "Verificato, chiudi D80"). Spec approved 2026-11-19 ("Sì"), including both open points with their recommendations. Mockup (Claude Design, approved 2026-11-19, "Approvo tutto"; choices drawn as raised buttons side by side per the composer's no-recessed-well preference): https://claude.ai/artifact/9cYmQzSQ6rYjV4nLYXUV7P — board 1 the Render dialog, board 2 preparing, offline and real-time progress, the overwrite question, the summary and the overflow stop, board 3 the File menu, Commands search and unavailable choices with their tooltips.
Builds on [D60](D60-Monitor-FX.md) (never rendered), [D26](D26-FX-And-Bus-Tracks.md) (bus tracks),
[D27](D27-Track-Folders.md) (folders), [D45](D45-Marker-Tracks.md) (range markers), [D90](D90-Locators.md)
(loop and project ranges), [D71](D71-Part-Edge-Time-Stretch.md) (prepared stretch audio),
[D77](D77-Gain-Trim-Automation.md) (gain stages), [D79](D79-Glue-Tool.md) (the existing offline render path)
and [D17](D17-Commands-And-Keybindings.md) (commands).

## Interview (2026-11-19)

- **Sources**, any combination in one render: the master mix; one stem per track; one stem per bus or
  folder (e.g. Strings, Brass, Percussion); limited to the selected tracks when asked.
- **Ranges**, one per render: the whole project, the loop locators, the time selection, or one file set per
  range marker (one cue per marker).
- **Formats**: WAV and AIFF at 16/24-bit PCM or 32-bit float, FLAC; MP3 only when a LAME executable is found.
  Sample rate: the project's or a chosen one. Optional normalisation (peak with optional true peak, or
  integrated LUFS) and dither when the output word length is below 32-bit float. Configurable tail.
- **Modes**: offline (faster than real time) and real time (the transport plays, the output is audible and
  captured, Stop cancels), chosen in the same dialog.
- **Stems are pre-master**: each stem is its channel's output (inserts, fader, pan, its sends' returns are
  not in it) before the master bus. With a neutral master, the stems sum to the mix.
- **Mute and solo**: mute is respected, solo is ignored. A muted track gives no stem unless it is chosen
  explicitly.
- **Files**: a folder (default `Renders/` beside the project) plus a name pattern with tokens and a live
  preview.
- **Flow**: `File > Render…` opens a dialog; settings are saved in the project as named presets; a command
  repeats the last render without the dialog; options to import the results as new audio tracks and to
  reveal the folder in Finder.
- **Acceptance by the composer**: listening to renders of a real project, and importing the stems into
  another DAW or a video editor to check alignment.

## Behaviour

1. **What is rendered.** The edit as it plays, minus Monitor FX (D60): Monitor FX lives after the master's
   output route and is never in the render graph, in either mode. Count-in, metronome, audition, preview and
   live input monitoring are not rendered. Before the graph is built the render calls
   `ProjectSession::syncGainStages()` (D77) and waits until every stretched or warped part in range has its
   prepared audio (D71), showing "Preparing audio…" in the progress row.
2. **Master mix.** The master bus after its inserts and fader, stereo, the solo state ignored.
3. **Track stems.** For each chosen track, its channel output pre-master: instrument, inserts, fader, pan
   and automation. Sends are not in the track stem; the return they feed is in that bus's stem. A track
   routed to a bus or folder is still rendered as its own stem when chosen.
4. **Bus and folder stems.** For each chosen bus or folder, its output pre-master, including everything
   routed into it.
5. **Null rule.** With the master's inserts bypassed and its fader at 0 dB, the sum of the top-level stems
   (every track and bus that feeds the master directly) equals the master mix within −90 dBFS, in offline
   mode. The dialog shows a note when the master has active inserts: "Master inserts are not in the stems."
6. **Mute and solo.** Muted tracks are silent in the mix and in the stems of buses they feed. A muted track
   is offered unticked; ticking it renders its stem as if unmuted. Solo never changes a render.
7. **Range.** Project: the D90 project range, otherwise 0 to the end of the last part. Loop: the loop
   locators (or their automatic fallback). Selection: the selected parts, earliest start to latest end (the
   arrangement has no separate time selection; D90 sets locators from a selection the same way); unavailable
   without one. Markers: every range marker on the marker tracks, one file set each, named by the marker;
   point markers are ignored; unavailable without range markers.
8. **Tail.** Seconds added after the range end (0–30 s, default 2 s), rendered and kept at full length, so every
   file of a set has the same length; the range start is never moved earlier. The tail is per render, not per
   marker.
9. **Format.** WAV, AIFF, FLAC; 16, 24 or 32-bit float (FLAC: 16 or 24); sample rate project or 44.1, 48,
   88.2, 96 kHz; every file is stereo (every channel is stereo, D26, so a mono stem would only fold a pan;
   the mockup's "Force stereo" is dropped). MP3 (128–320 kbps CBR) is listed when a `lame` executable is found
   in `/opt/homebrew/bin`, `/usr/local/bin` or a path set in Settings › Audio; otherwise it is disabled and its
   tooltip says why.
10. **Normalise.** Off, Peak (target dBFS, default −1.0, true peak optional) or LUFS integrated (target,
    default −23 LUFS, with a true-peak ceiling). Per file or with one common gain for the whole stem set,
    so stems stay in balance (default: common). The common gain brings the set's reference to the target (the
    mix when it is in the set, otherwise the loudest file) and is lowered so no file passes the peak or
    true-peak ceiling. A set is one range: each marker cue has its own gain. Normalisation runs after the
    render (Tracktion renders 32-bit float, its `LoudnessMeter` measures BS.1770-4 and true peak) and before
    encoding.
11. **Dither.** TPDF dither when the output is 16 or 24-bit PCM, on by default for 16-bit, off for 24-bit;
    never for 32-bit float or MP3.
12. **Real-time mode** (revised 2026-11-19, composer: "1× di Tracktion"). Tracktion's real-time render: the same
    graph and files as offline, paced at play speed for plugins that misbehave faster than real time. It is not
    audible. An audible capture of the output is postponed (TECH_DEBT.md).
13. **Offline mode.** Tracktion's `RenderSpecification` → `createRenderJob` → `RenderQueue`, one job per file
    with `includeSourceTracks` (sidechain and send sources play muted), on background threads, with a progress
    bar per file and a total; Cancel stops it: finished files stay, the partial file is deleted.
    Plugins that report they do not support offline processing are named in the dialog with a suggestion to
    use real time.
14. **Files and names.** Folder: default `<project folder>/Renders/`, created on demand. Pattern tokens
    `$project`, `$source` (track, bus, folder name or `Mix`), `$range` (marker name, `Loop`, `Selection`,
    `Project`), `$index` (track number), `$date`, `$time`; default `$project - $range - $source`. Illegal
    filename characters become `_`. The preview lists the first files. An existing file asks once per render:
    Replace all / Keep both (adds ` 2`) / Cancel.
15. **Presets.** Named presets are stored in the `.composer` file (an optional element, older files load
    with none and older apps ignore it); the dialog opens on the last used settings. A preset stores sources
    by track id, so a renamed track keeps its place; a deleted track drops out with a note.
16. **After the render.** Optional "Import as new tracks": one audio track per file, inserted below the
    last track, placed at the range start, one undo step. Optional "Reveal in Finder". A summary row lists
    files, durations and any warnings (offline-unsupported plugins, clipped peaks above 0 dBFS in 32-bit
    float are reported, not clipped).
17. **Commands (D17).** `Render…` (dialog), `Render Again` (last settings, no dialog; unavailable before
    the first render in this project), `Cancel Render`. All in Actions, Commands search and assignable;
    `Render…` default ⌥⌘R. Menus show live bindings.

## Out of scope

Bounce in place (D82), freeze (D81), disabled-track loading (D83), surround/multichannel stems beyond
stereo, video export, metadata (BWF timecode is a candidate follow-up; noted, not planned).

## UI

To be prepared in Claude Design and approved before implementation: the Render dialog (sources tree with
master, tracks, buses and folders; range; format; normalise and dither; tail; mode; folder and pattern with
preview; presets; after-render options), the progress row, the overwrite question and the summary. Components
come from `UI/Library` (value sliders for numbers, the shared pickers).

## Acceptance

1. Automated (`TransportTests` or a new `RenderTests`): mix render matches a known signal; the null rule
   (stems sum to mix); muted and solo cases; each range kind, including marker ranges and the tail; each
   format, bit depth and sample rate (header and length); peak, true peak and LUFS targets within 0.1 dB/LU;
   dither only where specified; Monitor FX absent; gain-curve and stretched parts rendered as they play;
   presets round-trip through save and reopen; pattern names and illegal characters; cancel leaves no files.
2. Real-time mode: its render equals the offline render of a deterministic project within −90 dBFS.
3. GUI: the dialog, Render Again, import and reveal work in the app (TEST_GUI.md section).
4. The composer listens to renders of a real project and imports the stems into another DAW or NLE, checking
   alignment.
5. Real-component snapshot matches the approved mockup.

## Resolved points

1. Real time is Tracktion's paced render (composer, 2026-11-19); no capture taps.
2. LUFS and true peak come from Tracktion's `LoudnessMeter` (BS.1770-4, 4× oversampled true peak), not an
   in-app implementation.

## Implementation (2026-11-19/20)

- **Engine** (`Source/ProjectSessionRender.cpp`): `renderSources`, `renderRanges`, `renderPlan`, `render`, presets and
  the last settings (`composerRenderPresets` on the edit root: `RENDERPRESET` children and `LASTRENDER`, outside the
  undo history; remembering the last settings keeps a clean document clean). Each file is one Tracktion job
  (`RenderSpecification` with `includeSourceTracks`, `createRenderJob`, `EditRenderer`) rendered in 32-bit float into
  a temporary folder, then the range's set is measured with Tracktion's `LoudnessMeter`, given its gains and encoded
  (`Source/RenderExport.cpp`: settings model, name pattern, LAME lookup, gains, TPDF dither, WAV/AIFF/FLAC/MP3 through
  JUCE's writers; `JUCE_USE_LAME_AUDIO_FORMAT=1`). The mix keeps Tracktion's master plugins; stems do not.
- **Stale routes** (found here): Tracktion stores a route into a channel as "track N" by position and rewrites it
  only on save, so after inserting channels the stored name can point at another channel. Writing a channel's output
  and putting it back made Tracktion re-read the stale name (each stem then contained the previous ones).
  `ProjectSession::settleTrackOutputs()` writes every route as it resolves before a render changes outputs; the glue
  render (D79) used the same rewrite and now calls it too.
- **Shared helpers**: `Source/RenderSupport.h` (`pumpUntil`, `StateRestore`) replaces the copies in the glue and ARA
  files.
- **UI**: `Source/RenderDialog.*` (board 1), `Source/RenderStatusView.h` (board 2), the three-way notice
  (`NoticeContent::cancel` in the kit), `MainComponent::openRenderDialog/runRender/renderAgain`, Settings › Render
  (LAME path). Commands `renderDialog` (⌥⌘R), `renderAgain`, `cancelRender` appended to the registry; Cancel Render is
  the one command not suspended during a render (`Commands::runsWhileSuspended`). Library: `UI/Library/views/render.md`.
- **Resolved differences from the board**: no "Force stereo" (every file is stereo); no "plugin does not support
  offline" caption (JUCE reports no such capability); the LAME path is in Settings › Render; Import is for one range
  only; Selected tracks ticks the channels selected in the arrangement and unticks the others; Dither defaults on
  when 16-bit is chosen.

## Tracktion's master stage (composer, 2026-11-20: "Sì, a 0 dB")

Tracktion's own master volume stage, which the app never showed or set, sat at −3 dB in every project and was part of
playback: everything heard was 3 dB under the faders, and the stems summed to the mix only with it at 0 dB.
`ProjectSession::neutraliseEngineMaster()` now holds it at 0 dB and centred for new documents and on open (an
import-time conversion, as D29's master: the opened document stays clean). Existing projects play 3 dB louder than
before; the Master channel (D29) remains the composer's master.

## Feedback (composer, 2026-11-20: "export funziona bene, solo 3 cose")

1. **MP3 rate**: the dialog had no choice. MP3 now shows 128 · 192 · 256 · 320 kb/s in place of the bit depths
   (default 320); a stored rate between them takes the next one up.
2. **Seconds at 100 %**: after the last file rendered, every file of the range was measured and encoded on the
   message thread with no progress, so the card froze. Rendering now fills 85 % of the bar; measuring and encoding
   run off the message thread one file at a time with the card showing "Finishing N of M".
3. **A track left soloed** (Audio.composer, "Questa è la via (Voce Giulia Raw)"): a headless render of the project
   changes no mute or solo, so the cause is the window. The card took the keyboard only if its window was active when
   it appeared; right after the Render window closes (and with Reveal in Finder bringing Finder forward) it often is
   not, so Return or Space reached the control that had the focus, such as a track's S button, which toggles solo.
   The card now takes the focus as soon as its window is active, and the main window is brought forward when the
   render starts. Not reproducible headless (no window peer in the tests): to confirm by the composer.
- Found while probing: a render that fills the disk said only "Could not write …"; it now says the disk is full.

## Evidence (2026-11-20, Debug macOS arm64, Tracktion 3.5 / JUCE 9.0.5)

- `cmake --build build-tracktion-matched --parallel 8`: app and tests build.
- `ctest --test-dir build-tracktion-matched --output-on-failure -j2`: 52/52 passed. New: `RenderPlayback`
  (`TransportTests --render`: settings and pattern model, gains, TPDF dither; mix and four stems with the stems summing
  to the mix under −90 dB, a track stem through a bus equal to the bus stem, every file range plus tail long, routes
  unchanged by the render, Tracktion's master stage at 0 dB (and a −3 dB document opening at 0 dB, clean), a muted track left out of the mix and rendered when chosen, solo ignored, mute and solo put
  back, real time equal to offline, loop, selection and two range markers, WAV 16/44.1, WAV 24/48, AIFF 24/96 and FLAC
  16/48 headers and lengths, MP3 through `/opt/homebrew/bin/lame`, peak per file at −3 dBFS, LUFS −23 common and per
  file within 0.1, keep both naming, cancel leaving no file, presets and last settings through save and reopen) and
  `RenderUI` (`ProjectSessionTests --render-ui`: commands, ⌥⌘R, availability, Commands search, the dialog's count,
  a render to its summary, Render Again's question and Keep both). Existing checks updated for the three commands
  and the File menu rows (`CommandChecks.h`, `ChromeAndToolsChecks.h`) and the Settings › Render category.
- `AudioProcessSession` failed once under `-j4` on Tracktion's `RenderManager` assertion ("Blocking function unable
  to complete") and passed three times alone and in the `-j2` run; the assertion is in its proxy renders, not D80's.
- The JUCE string and menu assertions printed by the window fixtures appear in `GlueUI` before D80 too.
- Real-component snapshots, compared with boards 1 and 2: `UI/Library/snapshots/render-dialog.png`,
  `render-summary.png`, `render-overwrite.png`.
- Not verified: Monitor FX absence is by construction (Monitor FX is the device's global output processor, never in
  an offline graph), not measured with a hosted plugin.
- Composer, 2026-11-20 ("Verificato, chiudi D80"): GUI gestures in the app, listening and stem import into another
  DAW or NLE confirmed; reported by the composer, not observed here. Re-run after the feedback fixes: build and
  `ctest -j2` 52/52 passed.
