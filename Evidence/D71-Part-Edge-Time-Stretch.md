# D71 — Part-edge time stretch for MIDI and audio · evidence

[Specification](../Specs/D71-Part-Edge-Time-Stretch.md)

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
