# D72 — Strip silence, normalise, reverse

Status: CLOSED 2026-11-14 — automated session, render and window checks and real-component snapshots pass;
user acceptance after the hand-driven checks and the part-menu fix: "Funziona, chiudi D72". Spec approved 2026-11-13 ("Approvo, fai il mockup"), including the three open points with their
recommendations. Interview 2026-11-13. Mockup (Claude Design, approved 2026-11-13, "Approvo tutto", after the
value-slider revision):
https://claude.ai/artifact/WVbhEKQzLmSgenbcg1M35P — board 1 reverse and part gain on the arrangement (badges,
preparing, gain drawing, name row close-ups), board 2 the Normalise call-out (Peak, Loudness/Together with the
over-0 warning, Each part exceptions, Analysing), board 3 the Strip silence call-out with the live preview and the
result, board 4 the audio part menu, Commands search and live bindings.
Builds on [D05](D05-Audio-Editing.md) (audio parts locked to real time, trims, split, the waveform, missing
media), [D70](D70-Fades-And-Crossfades.md) (fades, crossfades, `reconcileCrossfades`), [D71](D71-Part-Edge-Time-Stretch.md)
(stretched audio parts, the preparing bar, the name-row badge), [D16](D16-Part-Context-Menu.md) (part menu) and
[D17](D17-Commands-And-Keybindings.md) (commands). Gain automation and a manual part-gain control are D77.

## Interview (2026-11-13)

- **Non-destructive**: Reverse is a flag on the part (Tracktion renders a reversed proxy); Normalise sets the
  part's gain. The file in `Audio/` never changes; Undo or a reset command returns the part.
- **Normalise**: the dialog chooses **Peak (dBFS)** or **Loudness (LUFS, integrated)**, and **Each part** or
  **Together** (one common gain from the selection, so relative levels stay).
- **Strip silence**: a dialog with threshold, minimum silence length, pre-roll and post-roll and a live preview
  on the waveform of the regions that will go. Apply splits the part into pieces at their original positions
  and removes the silent stretches, one undo step.
- **Fades on pieces**: optional short fades in the dialog, fade in and fade out in ms (default 5 ms), written as
  D70 fades.
- **Reverse with trims, fades and stretch**: the visible region plays backwards; the fades stay on the edges
  where they are, the D71 stretch stays. A second Reverse returns to the original.
- **Part gain**: a name-row badge (for example `+4.2 dB`) when the gain is not 0 dB, the waveform redrawn with
  the gain, and a Reset Part Gain command. No manual gain control (D77).
- **Scope**: audio parts only; MIDI parts in a mixed selection are ignored.
- **Measured material**: the visible region of the part (its trimmed, played portion).

## Goal

Clean and level recorded or imported audio — a sampled cue, a temp track, a solo recording — without leaving the
arrangement or editing the file: drop the silence between phrases, bring parts to a delivery level, and flip a
swell or a cymbal for a reverse effect.

## Behaviour

### Reverse

- **Reverse** flips each selected audio part: a forward part becomes reversed, a reversed part forward. The part
  keeps its position, length, trims, fades, crossfades, stretch and gain; the audio inside its visible region
  plays from the region's end to its start. Fades stay on the edges they were on (a fade in still rises at the
  part's start).
- The waveform draws reversed. While Tracktion renders the reversed proxy, the part shows the D71 preparing bar
  and plays nothing new until it is ready (as a stretched part does). A name-row badge marks a reversed part.
- Trimming a reversed part trims what it shows: dragging the right edge outwards reveals audio that came
  *before* the region in the file. Split, copy, paste and duplicate carry the flag; each piece plays its own
  region reversed.
- One undo step: *Reverse audio part* / *Reverse audio parts*.

### Normalise

- **Normalise…** opens a call-out anchored to the selected part (the first selected audio part in time order):
  - **Mode** segment: Peak | Loudness.
  - **Target**: Peak −1.0 dBFS by default (−30 … 0 dBFS); Loudness −23 LUFS by default (−40 … −5 LUFS).
  - **Scope** segment: Each part | Together (shown with more than one audio part selected).
  - A result line: the gain that will be set (`+4.2 dB`, or a range `−1.3 … +6.0 dB` for Each part), and a
    warning when the resulting sample peak of any part exceeds 0 dBFS (only possible in Loudness mode).
  - Cancel, **Normalise** (primary, Return).
- Target is a [value slider](../UI/Library/components/fader.md#value-slider) (composer, 2026-11-13: never a typed field): drag, ⇧-drag fine, double-click the value to type it, double-click the travel to reset.
- The measurement covers each part's visible region before fades and before the part gain. Peak is the sample
  peak across channels; Loudness is EBU R128 integrated loudness (Tracktion's `LoudnessMeter`).
- **Each part**: each part gets the gain that brings its own measurement to the target. **Together**: one gain
  brings the loudest measurement of the selection (highest peak, or the integrated loudness of all regions
  together) to the target, and every part gets it.
- Normalise *sets* the gain; it replaces any gain the part had. The gain is clamped to −100 … +24 dB (Tracktion's
  range); a clamped part is named in the result line. A part whose region is digital silence is left unchanged
  and counted in the result line.
- The analysis runs off the message thread; the call-out shows *Analysing…* and the primary button waits for it.
  Escape cancels the analysis and closes. The last mode, targets and scope are remembered as application
  settings (not in the project).
- One undo step: *Normalise audio part* / *Normalise audio parts*.

### Part gain

- A part with a gain other than 0 dB shows a name-row badge (`+4.2 dB`, `−3.0 dB`, one decimal) after the D71
  stretch badge, and its waveform draws scaled by the gain (on top of the D05 waveform zoom).
- **Reset Part Gain** sets the gain of each selected audio part to 0 dB, one undo step.

### Strip silence

- **Strip Silence…** opens a call-out anchored to the selected part:
  - **Threshold**: −50 dB by default (−90 … −10 dB). A window counts as silent when its peak across channels is
    below it.
  - **Minimum silence**: 200 ms (10 ms … 5 s). Shorter quiet stretches are kept.
  - **Pre-roll**: 10 ms (0 … 1 s) kept before each sound. **Post-roll**: 50 ms (0 … 2 s) kept after each sound.
  - **Fade in / Fade out**: 5 ms each (0 … 500 ms), applied to the new edges of every piece.
  - A count line: `N pieces from M parts`.
  - Cancel, **Strip** (primary, Return).
- Every value is a value slider as in Normalise; the times use a logarithmic travel.
- **Preview**: while the call-out is open, every selected audio part dims the stretches that will be removed and
  marks the piece edges; the preview follows each control live and never changes the document.
- **Apply** (one undo step, *Strip silence*): each part becomes its kept pieces at their original timeline
  positions, with the gaps empty. Pieces keep the part's name, colour, gain, reverse flag and stretch. The first
  piece keeps the part's fade in if it starts at the part's start; the last keeps the fade out if it ends at the
  part's end; every other edge gets the dialog's fades (clamped by D70's limits). `reconcileCrossfades` runs
  inside the step, so an outer crossfade with an unchanged overlap stays.
- A part with no sound above the threshold is removed; the count line says so (`1 part is entirely silent and
  will be removed`). A part whose analysis finds no silence stays unchanged.
- Detection runs on the part's visible region, mapped through its stretch (positions are exact; the level is the
  source's) and its reverse flag. Pre- and post-roll never extend a piece outside the part.
- The last values are remembered as application settings.

### Availability

- All four commands need at least one selected audio part that is online (not missing) and no recording in
  progress; missing and MIDI parts in the selection are ignored. Normalise and Strip Silence are unavailable
  while a call-out of theirs is open. Reverse, Normalise and Strip Silence work during playback; the edit is
  heard when the engine picks it up (a reversed part after its proxy is ready).

### Commands

Registered in the shared registry (category Arrangement), listed in Actions and Commands search, with a
user-assignable keystroke and no default binding, and listed in the audio part menu with their live bindings:
**Reverse**, **Normalise…**, **Reset Part Gain**, **Strip Silence…**.

## Persistence

Reverse and gain are Tracktion's own clip properties (`isReversed`, the clip level's `dbGain`), saved with the
Edit and carried by copy, paste, split and duplicate. No schema bump: a document from before D72 opens with every
part forward at 0 dB. Strip silence produces ordinary audio parts. The dialog values are application settings.

## Out of scope

Destructive processing, gain automation and a manual gain control (D77), true-peak and short-term loudness, noise
gating or noise reduction, strip silence on MIDI parts, reversing MIDI (retrograde), batch processing of files in
the Browser.

## Open points (recommendations)

1. **Stretched parts' level**: the measurement reads the source region the part plays, not the rendered stretch
   (no render needed; Signalsmith keeps the level within a fraction of a dB). Recommended.
2. **Entirely silent part**: removed by Strip silence, with the count line warning. Recommended (Logic and Cubase
   do the same); the alternative is to leave it unchanged.
3. **Reverse during playback**: plays the old direction until the proxy is ready, then switches at the next
   graph rebuild, as a stretched part does. Recommended.

## UI designed (Claude Design, approved 2026-11-13)

- The Normalise call-out (Peak and Loudness, Each part and Together, the result line, the over-0 warning,
  *Analysing…*).
- The Strip silence call-out and the live preview on one and on several audio parts.
- The reversed badge, the gain badge next to the stretch badge, the waveform with gain, a reversed part
  preparing.
- The audio part menu with the four rows and their bindings; Commands search finding them.

## Acceptance

- A reversed part plays its visible region backwards, keeps its fades on the same edges, survives save and
  reopen, and a second Reverse restores the sample-identical forward render.
- Normalise Peak −1 dBFS on a part brings its rendered peak (before fades) to −1.0 dBFS ± 0.05 dB; Loudness
  −23 LUFS brings the region's integrated loudness to −23 LUFS ± 0.1 LU; Together keeps the level difference
  between two parts. Reset Part Gain restores the original render.
- Strip silence on a part with three phrases separated by silence produces three pieces at the original
  positions with the configured pre/post-roll and fades; the render outside the gaps equals the original apart
  from the fades. Undo restores the single part.
- The four commands appear in Actions and Commands search with assignable keys, and the part menu shows live
  bindings.
- A document from before D72 opens unchanged.

## Implementation

- **Analysis** (`Source/AudioAnalysis.*`): `Region` (a part's file seconds, stretch, reversed), `measure` (sample
  peak, Tracktion's `LoudnessMeter` integrated loudness, one peak per millisecond of the file in playing order),
  `Job` (a `juce::Thread` measuring every region; the message thread polls `done()` and reads the results after an
  acquire; destroying it cancels and joins), `normaliseGains` and `keptRanges` (pure), the call-outs' settings in
  the engine's properties file.
- **Session** (`Source/ProjectSessionAudioProcess.cpp`): `canProcessAudioParts`, `reverseAudioParts` (Tracktion's
  `isReversed`, offset mirrored to `maximum − offset − length`), `audioAnalysisRegions` (the original file's region,
  mirrored for a reversed part), `setAudioPartGains` / `resetAudioPartGain` / `canResetAudioPartGain` (the clip
  level's `dbGain`, clamped to −100 … +24 dB), `stripSilence` (Tracktion splits at every piece edge, the silent
  segments are removed, the pieces' fades written through D70's writer, `reconcileCrossfades`, the pieces
  selected), `applicationSettings`. `AudioPartView` adds `reversed` and `gainDb`; a reversed part is `preparing`
  until Tracktion's reversed render exists (its render job gives the fraction).
- **Window**: `Source/AudioProcessViews.h` (`AudioProcessView`, `NormaliseView`, `StripSilenceView`);
  `Arrangement::showNormalise`, `showStripSilence`, `launchAudioProcess`, `audioPartTooltip`, the strip preview
  state; the timeline's `paintPartWaveform` (reverse, gain), `paintStripPreview`, the caption's three badges and
  `getTooltip`. Kit: `Icon::reverse`.
- **Commands** (four, category Arrangement, unbound, in the audio part menu with live bindings): Reverse,
  Normalise…, Reset Part Gain, Strip Silence… (`CommandChecks` counts 465).
- **UI Library**: `views/arrangement.md` (D72 section), `components/callout.md`, `components/icons.md`; the
  value-slider rule in `foundations.md`, `components/fader.md`, `components/text-field.md`.

## Resolved points and differences from the mockup

- **Together in Loudness** brings the duration-weighted power mean of the parts' integrated loudness to the target
  (one gain), rather than re-gating their blocks together: the files may have different sample rates.
- **Rendered level**: the part itself reaches the target (its measurement plus its gain); the rendered mix also
  carries the track's pan law, so the render checks measure the change the gain makes.
- **Strip pieces** are cut on 1 ms windows of the file, mapped through the stretch; a reversed part's windows run in
  playing order.
- **Call-outs in headless checks** dismiss themselves once the message loop runs (as D05's waveform zoom); the window
  checks drive them directly while open.
- Mockup details kept: the badge order, the preparing bar, the 60 % dimming, the capLight edges, the dashed accent
  threshold, raised choice buttons, value sliders with typed values; the Strip Silence call-out opens beside its part
  when there is no room below it.

- **Fix after the composer's first try (2026-11-14)**: the part menu passed only the D70 ids to the registry, so its
  D72 rows (and D71's Reset Stretch) did nothing from the menu while Commands worked. `performPartAction` now passes
  the contiguous range from Fade In to Playhead to Strip Silence; `AudioProcessUI` runs each row through the menu's
  result path.

## Validation (2026-11-14)

Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `rtk proxy cmake --build build-tracktion-matched -j8` succeeded; `rtk proxy ctest -j4 --output-on-failure` in
  `build-tracktion-matched` passed 29/29, including the three new tests. The window tests print the same JUCE
  assertions as before D72 (`juce_String.cpp:314`, `juce_PopupMenu.cpp:1953`, `juce_MainMenu_mac.mm:731`).
  `build-style-kit` built and passed 1/1 (the new glyph inside its target).
- `AudioProcessSession` (`ProjectSessionTests --audio-process`, `Tests/AudioProcessChecks.h`): the gains (Peak and
  Loudness, each and together, the +24 dB clamp, silence) and kept pieces (rolls, minimum silence between pieces and
  at the edges, a stretched part, joined rolls, nothing above the threshold) as pure functions; the measurement of a
  six-second file (peak, 1 ms windows, three phrases, a trimmed and a reversed region, digital silence) and of a
  997 Hz tone (−9.0 LUFS ± 0.2); the job and its cancellation; Reverse (offset 1 → 2 s, fades kept, the reversed copy
  prepared, one undo step, on a stretched part); gains (set, clamp, undo, Reset Part Gain); save and reopen; Strip
  silence (three pieces in place, the new edges' fades, the gain kept, selected, one undo step, the part's own fades
  at its edges, a silent part removed, no silence unchanged, a reversed part's pieces reversed with one phrase each).
- `AudioProcessPlayback` (`TransportTests --audio-process`): a rising ramp renders as the original backwards
  (< 0.001) and, reversed back, sample-identical; Normalise Peak raises the render by the gain and the part peaks
  at −1.0 dBFS; Loudness raises the render's integrated loudness by the gain and the part reads −23 LUFS; Reset Part
  Gain renders the original; Strip silence renders the original inside each piece and silence between them.
- `AudioProcessUI` (`ProjectSessionTests --audio-process-ui`): Commands search, availability (a MIDI selection, while
  a call-out is open), the menu's four rows in order with a live binding, Reverse through the registry, the
  preparing state, the tooltip, Reset Part Gain; Normalise (analysing, Peak and Each part, the target's text and
  typed value, Loudness Together with one gain, Return applies, the values remembered, one undo step); Strip Silence
  (the preview's three pieces and count line, typed ms and s and the log travel, a threshold above the audio removes
  the part, Escape clears the preview, Return strips into three selected pieces, one undo step).
- **Real-component snapshots** (`ProjectSessionTests --audio-process-ui UI/Library/snapshots`): `audio-reverse.png`,
  `audio-gain-badges.png`, `normalise-analysing.png`, `normalise-callout.png`, `strip-silence-callout.png`,
  `strip-silence-preview.png`, compared with boards 1–4.
- **App**: the Debug app built and launched with `open -n`; its process was verified. No gesture was driven by hand
  and nothing was listened to yet.
