# D71 — Part-edge time stretch for MIDI and audio

Status: CLOSED 2026-11-13 — automated session, window and render checks and real-component snapshots pass;
user acceptance after the hand-driven checks and listening: "Fatte prove e ascolto, possiamo chiudere". Spec approved 2026-11-13 ("Approvo"), including the
three open points with their recommendations (prepared stretching, the audio-only badge, a kit-drawn cursor);
mockup approved 2026-11-13 ("Approvo"). Interview 2026-11-13.
Mockup (Claude Design, approved 2026-11-13): https://claude.ai/artifact/MunZusFeJH89xRSmwgJvDv — board 1 the
stretch on the arrangement (Control-hover cursor, a MIDI right-edge stretch snapped, an audio left-edge stretch
with scaled fades, the ratio badge, the preparing bar, the 400 % limit; cursor and name-row close-ups), board 2
Reset Stretch in the audio part menu, Commands search and the menu row with a live binding.
Builds on [D34](D34-Part-Resize.md) (right-edge resize), [D05](D05-Audio-Editing.md) (audio parts locked to
real time, the left and right trim bands, the waveform), [D70](D70-Fades-And-Crossfades.md) (fades, crossfades,
the drag readout, Cmd snap on audio), [D66](D66-MIDI-Takes.md) (takes and comp sections inside a MIDI part),
[D63](D63-Articulation-Lanes.md) (articulation directions stored with the part), [D16](D16-Part-Context-Menu.md)
(part menu) and [D17](D17-Commands-And-Keybindings.md) (commands). Algorithm choice per part is D75; audio
quantise through warp markers (D73) and the global pitch change (D78) reuse the stretcher chosen here.

## Interview (2026-11-13)

- **Gesture**: **Control + drag** on a part's edge band stretches instead of trimming or resizing. No new
  handle: the fade handles keep the top corners (D70), the rest of the band keeps trimming.
- **MIDI**: everything inside the part scales with it: note starts and lengths, controller events (CC, pitch
  bend, aftertouch), articulation directions, every take and the comp boundaries.
- **Audio engine**: Signalsmith Stretch (MIT, bundled with Tracktion, pitch preserved). The question was whether
  to adopt an external library now, since D73, D75 and D78 depend on it; Rubber Band (GPL or paid licence) and
  zplane élastique Pro (paid licence) were weighed. Decision: Signalsmith now, with the stretch mode stored per
  part, so D75 can add another engine without changing existing projects.
- **Fades** on a stretched audio part stretch with it, by the same ratio.
- **Snap**: as the trim. MIDI: the stretched edge snaps to the grid, Alt frees it (D34). Audio: free, Cmd snaps
  to the grid (D70).
- **Selection**: Control + drag on one selected part stretches every selected part by the same ratio, each
  anchored at its own opposite edge.
- **Reset and limits**: audio stretch is non-destructive and a **Reset Stretch** command returns a part to
  100 %. The ratio stays between 25 % and 400 %. MIDI stretch rewrites the notes (Undo restores them).

## Goal

Fit a phrase or a recorded part to a new length by pulling its edge — a cue shortened to a cut, a MIDI line
played at half time, a director's temp audio fitted to a scene — without editing notes or bouncing audio.

## Behaviour

### Gesture (arrangement)

- With **Control** held, the pointer over a part's left or right edge band shows the stretch cursor (a
  horizontal resize cursor with a stretch mark) instead of the trim cursor. The band is the same six pixels as
  D34/D05, below the D70 fade handles. A MIDI part, which has no left trim band today, gets one for Control only.
- **Control + drag** on the right edge stretches with the start fixed; on the left edge, with the end fixed.
  Releasing Control during the drag does not switch to trim: the gesture keeps the mode it started in.
- **Control + click without moving** opens the part's context menu on release, as Control-click does today on
  macOS. The stretch starts only once the pointer moves past the drag threshold.
- While dragging, the part's content redraws scaled (notes, waveform, fades) and a **readout chip** shows the
  ratio and the new length: `125 % · 4.2.000` for MIDI (bars.beats.ticks length), `125 % · 3.240 s` for audio,
  in the D70 readout's style. Escape cancels; release commits one undo step (*Stretch MIDI part*, *Stretch audio
  part*, *Stretch parts*).
- **Snap**: MIDI parts snap the dragged edge to the arrangement grid, Alt frees it. Audio parts move freely,
  Cmd snaps the dragged edge to the grid. In a mixed selection the grabbed part's kind decides.
- **Selection**: when the grabbed part is selected, every selected part (MIDI and audio) stretches by the
  grabbed part's ratio, each anchored at its own opposite edge (right-edge drag anchors every start, left-edge
  drag anchors every end). Only the grabbed edge snaps; the others follow the ratio. An unselected part
  stretches alone and becomes the selection, as a trim does.

### MIDI parts

- The ratio is `newLength / oldLength`. Every position inside the part maps to `anchor + (position − anchor) ×
  ratio`, in beats: note starts and ends, controller events, articulation directions, the comp section
  boundaries and the notes of every take (D66), including takes not in the comp.
- A note never becomes shorter than one tick (1/960 beat). Notes on the grid may land off the grid after a
  non-integer ratio; that is expected and Quantise fixes it.
- Region automation (D61.2, the curves that live in the part) scales with the content; Track automation is not
  part of the part and is not stretched. A loop range that covered the whole part follows it, as in D34.
- The stretch is destructive: the part keeps no ratio, so stretching again starts from 100 %. The 25–400 % limit
  applies per gesture.
- A left-edge stretch moves the part's start; it never goes before beat 0 or past the project limit.

### Audio parts

- The part plays its file at a speed ratio, **pitch preserved**, through Signalsmith Stretch (default quality).
  The ratio and the stretch mode are stored on the part. The part stays locked to real time (D05): a tempo change
  neither moves nor stretches it further.
- The ratio shown and limited is the part's total: a part at 200 % can be stretched to at most 400 % or
  compressed to 25 %. The drag stops at the limit and the readout shows it.
- The part keeps the same range of its file: stretching changes how long that range plays, never which audio is
  in it. Trimming afterwards works in stretched time, as before.
- **Fades** scale with the ratio. A **crossfade** is the overlap with the neighbour (D70), so it follows the new
  geometry: stretching into a neighbour creates or lengthens a crossfade, stretching away shortens or ends it.
- A part whose ratio is not 100 % shows the ratio in its name row (`↔ 125 %`).
- Changing a ratio prepares the stretched audio in the background (see the open point on proxies). While it is
  being prepared the part shows a thin progress bar in the name row and plays silent; playback and render
  resume on it as soon as it is ready.
- **Reset Stretch** sets the selected audio parts back to 100 %, start fixed, fades scaled back. If the
  unstretched length would run past the file's end it is clamped there.
- A **missing** audio part (D05) cannot be stretched or reset; the status bar says why.

### Commands

- **Reset Stretch** (part context menu, under the trim/fade group; Actions list; Commands search; assignable
  keystroke, none by default). Enabled when a selected audio part has a ratio other than 100 %.
- The stretch itself is a gesture, like the trim and the fades; it has no command.

## Edge cases

- A shortening stretch on MIDI never cuts notes: notes shrink with the part.
- Stretching a MIDI part with articulation directions runs the same preflight as a move or resize; a refused
  preflight leaves the part unchanged and reports the reason.
- A stretch that would overlap the next part on the track behaves as a resize does today: MIDI parts may
  overlap, audio parts crossfade (D70).
- Split (D92) of a stretched audio part: both pieces keep the ratio. Copy, paste and duplicate keep it.
- Stretching a part while the transport plays: MIDI plays the new notes on the next block; an audio part is
  silent until its stretched audio is ready (or immediately, if the open point picks real-time stretching).
- Undo and redo of an audio stretch restore the ratio, the position, the offset and the fades in one step.
- Old projects open unchanged: every existing audio part is at 100 %. No `.composer` schema bump: the ratio and
  mode are Tracktion clip properties, the MIDI changes are note data.

## Acceptance

- Control + drag on the right and left edges of a MIDI part scales notes, controllers, articulations, takes and
  comp boundaries, anchored at the opposite edge, snapped to the grid (Alt free); one undo step.
- Control + drag on an audio part changes its length at the same pitch, anchored at the opposite edge, free
  (Cmd snaps); its fades scale; crossfades follow the overlap; the ratio is shown on the part and stays within
  25–400 %; one undo step. Reset Stretch returns it to 100 %.
- A multi-selection stretches by one ratio in one undo step.
- Control-click without a drag still opens the part menu; plain drag on the edge still trims or resizes.
- Save and reopen keep every ratio; a render of a stretched part matches its playback.
- Reset Stretch is in the registry, the Actions list, Commands search and accepts a user keystroke; the menu
  shows the live binding.

## Out of scope

- Algorithm choice per part and quality presets (D75); warp markers and audio quantise (D73); varispeed (pitch
  following speed); formant control; the global pitch/key change (D78).
- Stretching from the piano roll's part-end grip; a numeric "stretch to length" dialog; stretching to the
  locators.
- Stretching track automation with a part.
- Tempo-following (auto-tempo) audio parts: audio stays locked to real time (D05).

## Open points for approval

1. **Prepared (proxy) or real-time stretching for audio.** Recommendation: **prepared**, Tracktion's default:
   the stretched audio is rendered off the audio thread into Tracktion's cache, so playback costs no more CPU
   than an unstretched part and the audio callback does no stretching. The cost is a short wait after each
   change (the progress bar above), in which the part is silent. Real-time stretching would sound immediately
   but runs Signalsmith in the audio callback for every stretched part, raising CPU with many stretched parts.
2. **Name-row badge** `↔ 125 %` on stretched audio parts only (MIDI keeps no ratio). The mockup will show it.
3. **Stretch cursor**: JUCE has no stretch cursor; a custom cursor image drawn by the kit (two arrows with a
   compressed bar), designed in the mockup.

## Implementation

- **Engine**: `TRACKTION_ENABLE_TIMESTRETCH_SIGNALSMITH=1` on `ComposerSession` (public, so the app, the tests and
  every Tracktion TU agree). Signalsmith Stretch ships inside the paired Tracktion checkout (MIT; Tracktion
  registers its licence notice). A stretched part gets `TimeStretcher::signalsmithDefault` as its stored mode.
- **Session** (`Source/ProjectSessionStretch.cpp`): `stretchLimits(parts, fromLeft)` gives the gesture ratios the
  parts accept together or a refusal (recording, a missing audio part, a looped MIDI part); `stretchParts(parts,
  ratio, fromLeft)` runs the D63 preflight, then one transaction (*Stretch MIDI part*, *Stretch audio part*,
  *Stretch parts*). MIDI: `MidiList::rescale` (notes, controllers, sysex) with a one-tick floor, `takes::scale`
  (comp sections, parked events), directions times the ratio, `scaleRegionAutomation`, then the position with
  the offset recomputed so a part-local position p becomes p × ratio from the anchored edge. Audio: speed divided
  by the ratio, offset and fades times the ratio, then `reconcileCrossfades`. `resetStretch` /
  `canResetStretch` return audio parts to 100 % (start fixed, fades scaled back, clamped to the file).
- **Stretched time**: an audio part's offset is in its stretched time. `AudioPartView.sourceSeconds`, the D05
  resize limit, the relink check and the D70 crossfade extension now use `getMaximumLength()` (file length ÷
  speed); the waveform divides offsets by `AudioPartView.stretch` to read the file. The view also reports
  `preparing` / `prepared` from Tracktion's proxy generator.
- **Arrangement**: `StretchDrag` / `StretchHover` in the timeline: `stretchEdgeAt` (both bands, any part, never a
  fade handle), `updateStretchHover` from `mouseMove` and `modifierKeysChanged`, `armStretch` before the popup
  branch of `mouseDown`, `dragStretch` (snap rules, the session's limits), `finishStretch` (the part menu when
  the pointer never moved), `stretchedPart` / `stretchedView` for the preview, `paintStretchOrigin`,
  `paintAudioCaption` (badge, preparing bar), `paintStretchOverlay` with `stretchReadout`. The 25 Hz timer
  repaints while a painted part is preparing. Escape and `cancel()` drop the gesture.
- **Kit**: `style::stretchCursor()` / `stretchCursorImage()`. **Commands**: `command::resetStretch` (Arrangement,
  unbound), in the audio part menu through the registry with its live binding.
- **UI Library**: `views/arrangement.md` (Part-edge time stretch), `components/icons.md` (the cursor),
  `foundations.md` (Pointer); snapshots `stretch-hover.png`, `stretch-midi.png`, `stretch-audio.png`,
  `stretch-badge.png`.

## Resolved points and differences from the mockup

- **Audio limit is the total.** For MIDI the 25–400 % bound is per gesture (no ratio is kept); for audio it is the
  part's total only, so a part at 125 % can go from 20 % to 320 % in one gesture. A mixed selection takes the
  intersection.
- **Fade handles**: the band defers to a D70 handle exactly where `fadeHandleAt` hits (the corner of an edge with
  no fade, or the fade's end), as the trim already does; elsewhere the full band height stretches.
- **Preparing bar**: a render that has not started yet shows an empty bar (Tracktion reports 1.0 for no job).
- **Mockup details kept**: the Control-hover band at 18 % ink, the dashed original edge, the chip aligned to the
  dragged edge, the badge after the name. The multi-part preview shows no lift shadow (the D34 resize has none).
- **Inline parts** (D49) draw the plain note preview while they stretch; take comp marks are hidden during the drag.

## UI designed (Claude Design, approved 2026-11-13)

- The Control-hover stretch cursor on both edges of a MIDI and an audio part.
- A MIDI part and an audio part mid-stretch: scaled content, the readout chip for both kinds, the limit state.
- The `↔ 125 %` badge and the preparing progress bar in an audio part's name row.
- The part menu with Reset Stretch and its binding; Commands search finding it.

## Validation (2026-11-13)

Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `rtk cmake --build build-tracktion-matched --parallel 8` succeeded; `rtk proxy ctest --test-dir
  build-tracktion-matched -j4 --output-on-failure` passed 26/26, including the three new tests below. The window
  tests print the same JUCE assertions (`juce_String.cpp:314`, `juce_PopupMenu.cpp:1953`, `juce_MainMenu_mac.mm:731`)
  as before D71 (AudioFadesUI prints the identical set). `rtk cmake --build build-style-kit` and its ctest passed 1/1.
- `StretchSession` (`ProjectSessionTests --stretch`, `Tests/StretchChecks.h`): MIDI limits (25–400 % per gesture,
  a left edge never before beat 0); a 150 % right-edge stretch scales note starts and lengths, CC1 points, two
  articulation directions and two region automation points, keeps pitch and velocity, one undo step; a 50 %
  left-edge stretch keeps the end; a part with two takes scales the comp boundary (4 → 8), both takes' playing
  notes and a parked note. Audio: 125 % gives five seconds with the fades scaled (0.625 s, 1.25 s) and the file
  ten seconds in stretched time; the proxy is prepared; the total limit (20–320 % from 125 %, exactly 400 %, past
  it refused); Reset Stretch back to four seconds and the fades, one undo step, nothing left refused; a left-edge
  stretch with a 1 s offset keeps the end and the audio under it; stretching into a neighbour crossfades the new
  0.5 s overlap; a two-part selection halves in one step; a stretched part bounds a mixed selection; save and
  reopen keep 200 % and the Signalsmith mode.
- `StretchUI` (`ProjectSessionTests --stretch-ui [folder]`, `Tests/StretchUIChecks.h`): both bands are targets, the
  middle is not, a fade handle keeps its corner; Control-hover lifts the band, released it does not; Control-click
  without a drag opens the part menu and stretches nothing; a MIDI right-edge drag snaps to 125 % with the
  readout "Stretch 125 % · 2.2.000 · grid" and a ten-beat preview, release stretches the notes, one undo step;
  Alt frees it; Escape cancels; an audio left-edge drag follows the pointer (125 %, seconds readout), release keeps
  the end and scales the fades; Cmd snaps an audio edge; a part at 200 % stops at "Stretch 400 % · limit"; a
  two-part selection halves, one undo step; Reset Stretch is in the audio part menu (enabled), found by Commands
  search, unbound by default, shows an assigned binding live and runs through the registry.
- `StretchPlayback` (`TransportTests --stretch`, `Tests/StretchPlaybackChecks.h`): after the proxy is prepared, a
  two-second 440 Hz tone stretched to 150 % renders 440 Hz (±1 %) for 3.0 s (±60 ms) at the plain level (±20 %
  RMS); compressed to 50 %, 440 Hz for 1.0 s; after Reset Stretch the render is the imported two seconds.
- Exact-list checks extended: the registry now holds 461 actions (`CommandChecks`), the D05 audio part menu lists
  Reset Stretch (`AudioEditingUIChecks`).
- **Real-component snapshots** (`UI/Library/snapshots/stretch-*.png`) compared with the approved boards: the
  lifted band, the MIDI preview with the snapped chip and the dashed original end, the audio left-edge preview
  with scaled fades and the live badge, the badges at 125 %, 80 % and 400 % with the preparing bar and dimmed
  waveform. Differences are listed under Resolved points.
- **User checks:** the composer drove the gestures in the running app and listened, asked for the faster
  preparation (Follow-up below), accepted the remaining silence and closed D71: "Fatte prove e ascolto, possiamo
  chiudere".

## Follow-up: preparation speed (2026-11-13)

The composer found that a changed part took several seconds to sound: "ci mette diversi secondi a renderizzare una
parte modificata". Measured with `TransportTests --stretch` (a 60 s stereo part stretched to 125 %, Debug):

| Change | Prepared in |
| --- | --- |
| As implemented | 11 072 ms |
| Stretcher TU built `-O3` in every configuration (`cmake/TracktionMidiSafety.cmake`) | 1 219 ms |
| Tracktion's 600 ms proxy wait cut on the next message turn (`prepareNow` in `ProjectSessionStretch.cpp`) | 566 ms |

- Signalsmith's FFT code unoptimised was the cost; Release builds were never affected. The optimised TU is
  `D63-tracktion_engine_timestretch.cpp` only (it also holds SoundTouch and the other stretchers' wrappers).
- `AudioClipBase::changed()` re-arms Tracktion's 600 ms wait after the edit, so `prepareNow` posts to the next
  message-loop turn and calls `beginRenderingNewProxyIfNeeded()` twice (arm, then cut a running wait to 1 ms),
  through a `SafeSelectable` so a part or document gone by then is skipped (a strong `Clip::Ptr` outlived the
  Edit and crashed on close). Stretch and Reset Stretch use it; undo and redo of a stretch still wait 600 ms.
- `StretchPlayback` now reports the minute's preparation time and fails above 5 s.
- The remaining silence while a part prepares is accepted (composer, 2026-11-13: "è una cosa che posso
  tranquillamente sopportare"); real-time stretching while the proxy renders is not pursued.

## Risks

- A stretched audio part is silent until its proxy is ready (about 0.6 s per minute of stereo audio on this
  machine, the render running on Tracktion's proxy thread; undo and redo add Tracktion's 600 ms wait); a proxy render that fails
  leaves the part marked preparing. Proxies live in Tracktion's temporary folder, not in the package, and are
  rebuilt after a reopen.
- D80 (render/mixdown) must wait for prepared audio before rendering, as `StretchPlayback` does.
- On Windows Control is also Command; the gesture would need another modifier there.
