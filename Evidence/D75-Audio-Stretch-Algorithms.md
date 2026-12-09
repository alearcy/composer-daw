# D75 — Audio stretch algorithms · evidence

[Specification](../Specs/D75-Audio-Stretch-Algorithms.md)

## Implementation (2026-11-17)

- **Renderer** (`Source/AudioQuantise.h/.cpp`): `renderWarp` became `renderStretch(source, destination, Plan)`; a
  `Plan` is the warp markers, the edge ratio, the mode and (Rhythmic) the attacks; the copy is `ratio` times as long.
  Polyphonic and Light: D73's continuous Signalsmith stream (default / cheaper preset), primed with `outputSeek` and
  fed `inputLatency` ahead, so no stretcher latency reaches the copy; markers splice the source's own samples.
  Rhythmic: the map plays each attack's window (8 ms before to 40 ms after) at speed 1, the source spliced there,
  and the stretcher restarts inside each window and never hears the next attack (no pre-echo). Tape: a Blackman-
  windowed sinc resampler through the map, low-passed below 1 / speed when it reads faster. `stretchKey` equals
  D73's `warpKey` for a plain warp, so pre-D75 warp copies stay valid. `Source/StretchMode.h` holds the modes, their
  stored names, UI names, engine lines and tooltips.
- **Session**: `composerStretch` (ratio) and `composerStretchMode` (part, track, edit). `ProjectSessionStretch.cpp`
  writes the ratio (`setStretchRatio`; Tracktion's speed follows only in ARA, `applyStretchSpeed`), resolves and
  sets the modes (one undo step each; `reprepare` syncs the parts that follow a changed default) and adopts a
  pre-D75 speed on open (`adoptEarlierStretch`). `ProjectSessionQuantise.cpp`'s copy bookkeeping (D73) now covers
  every stretched or warped plain part: the expected copy is named by the plan; the previous copy plays until the
  new one exists; a source set by anyone else becomes the original unless it is one of our copies; Rhythmic waits
  for its first transient detection. Slice gap warps are flagged (`gap`) and render Polyphonic on a Tape part.
  ARA: entering it restores the original file (also after an undo, in `reconcileAra`), leaving it prepares the copy.
  Views draw a part that plays a copy from its original through map and stretch (`originalSeconds > 0`);
  `playedLength` replaces Tracktion's maximum length for stretched-time limits (trim, slip, crossfade, reverse).
- **Window**: commands `stretchModeAuto…Tape`, `trackStretchModeAuto…Tape`, `projectStretchModePolyphonic…Tape`
  (`Commands.h`, appended; the part menu dispatches the first group); the part menu's Stretch Mode submenu
  (`Arrangement::stretchModeMenu`, also the drawer's Mode), the track menu's Default Stretch Mode, File › Project
  Stretch Mode; the name row's mode and Tape semitones, the tooltip, the pending bar; the drawer's Stretch section
  (`AudioEditorDrawer.h`, `AudioEditorPanel::describeStretch`). Status row texts as approved.

## Evidence (2026-11-17)

- Build: `cmake --build build-tracktion-matched -j10` (app and both test executables).
- `TransportTests --stretch-modes` (ctest StretchModesPlayback): every mode at 50/150/200/400 % from the renderer,
  and every mode at 200 % through the session (D71's stretch). Half-peak rises of the 30 ms bursts: Polyphonic
  0.1–0.6 ms, Light 0.1–0.6 ms up to 200 % (400 %: 3–17 ms of spectral smear, no latency); Rhythmic ≤ 0.02 ms
  and onsets ≤ 0.021 ms at every ratio; Tape ≤ 0.23 ms. Through the session at 200 %: 1.0596/2.0396/2.9396 s
  (Polyphonic) against 1.06/2.04/2.94 s — the D71 proxy played 1.2385/2.2185/3.1185 s. Pitch: 440.0 Hz kept by
  Polyphonic, Rhythmic and Light at every ratio; Tape 880/293.3/220/110 Hz (session 219.6 Hz at 200 %). Warp +
  150 % in every mode: 0.75/1.5/2.25 s exactly.
- `ProjectSessionTests --stretch-modes` (StretchModesSession): resolution, undo and redo of each level, the copy
  (twice as long at 200 %, speed 1), a track default leaving an own mode, Rhythmic detecting first while the Tape
  copy plays, a project default preparing only its followers (counts for the status row), save and reopen (copies
  play at once), a pre-D75 speed adopted.
- `ProjectSessionTests --stretch-modes-ui` (StretchModesUI): the three submenus' rows and ticks, a mixed selection,
  fourteen commands in Commands search, availability, a live binding on a menu row, the tooltip, the pending copy,
  the drawer's Stretch section. Snapshots `UI/Library/snapshots/stretch-modes-arrangement.png` and
  `audio-editor-stretch.png`, compared with boards 1–4: rows, order, the name row's ` · Rhythmic`/` · Tape`,
  `↔ 200 % · −12 st`, the drawer's Mode/Stretch/engine lines match.
- Full suite: `ctest -j6` in `build-tracktion-matched`, 42/42 passed (StretchModesSession, StretchModesUI and
  StretchModesPlayback new; D71, D72, D73, D87, D98 and command-count expectations updated for D75).

## 2026-12-09 — Deterministic render

- CI on `main` (run 48360895234, merge of PR 31) failed `StretchModesPlayback`: Polyphonic 400 % half-peak rise
  20.017 ms against the 20 ms limit. Twenty local runs of the same binary gave 3.9–19.9 ms: Signalsmith Stretch
  seeds its phase randomisation (above 2×) from `std::random_device`.
- Fix: a fixed seed in `renderStretch`. Seeds 1–5 gave Polyphonic / Light 400 % rises of 9.6/4.3, 6.8/6.4,
  12.9/4.1, 19.7/2.8, 3.9/5.0 ms; seed 2 was kept as typical of the earlier spread (not the best case). New check:
  the same plan renders the same copy, sample for sample. Local: 5 runs identical; `ctest -R "Stretch|Quantise|Warp"`
  9/9 passed.
