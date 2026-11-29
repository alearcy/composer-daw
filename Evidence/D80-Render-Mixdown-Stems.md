# D80 — Render: mixdown and stems, Monitor FX excluded · evidence

[Specification](../Specs/D80-Render-Mixdown-Stems.md)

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
