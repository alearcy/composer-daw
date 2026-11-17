# D75 — Audio stretch algorithms

Status: DONE 2026-11-17 — automated session, render and window checks pass; listening and hand-driven checks
accepted by the composer ("Accetto D75"). APPROVED 2026-11-17 ("Approvo"), including the three open points with their recommendations; two
implementation decisions on 2026-11-17 (Rhythmic's engine, one renderer for every stretch). Interview 2026-11-17. Mockup (Claude Design, approved 2026-11-17, "Approvo tutto"): https://claude.ai/artifact/68vWJEAYL8k4rKHxLp1sy7 — board 1 the part
menu's Stretch Mode submenu (Auto naming its source, a mixed selection, a part with its own mode, the ARA row
disabled), board 2 the track menu and File menu defaults with the status row, board 3 the drawer's Stretch section
and the arrangement states (re-preparing, Tape's semitone badge, a Slice gap on a Tape part), board 4 Commands
search.
Builds on [D71](D71-Part-Edge-Time-Stretch.md) (part-edge stretch, the ratio on the part, prepared stretching,
the preparing bar, Reset Stretch), [D73](D73-Audio-Quantise.md) (warp markers and their own render,
`renderWarp`, the audio editor drawer), [D87](D87-ARA-Support.md) (an ARA part stretches in its plugin),
[D11](D11-Track-Context-Menu.md) (track menu), [D16](D16-Part-Context-Menu.md) (part menu) and
[D17](D17-Commands-And-Keybindings.md) (commands). D78 (global pitch/key change) will reuse the mode chosen here.

## Interview (2026-11-17)

- **Engines**: only those bundled with Tracktion. Rubber Band (GPL or paid licence) and zplane élastique (paid
  SDK) are out; the mode is stored per part as a stable name, so a future engine is added without touching
  existing projects. **Revised 2026-11-17 during implementation** (composer: "Signalsmith + attacchi"):
  SoundTouch turned out to be LGPL 2.1 (relinking obligations for a statically linked app), so Rhythmic is
  Signalsmith Stretch with each attack kept from the file — no LGPL code.
- **Where**: per part (part menu, audio editor drawer), a per-track default and a project default.
- **Inheritance**: a part is **Auto** until the composer gives it a mode: Auto follows its track's default, and a
  track's default may itself be Auto, following the project. Changing a default re-prepares only the parts that
  follow it.
- **Names**: by material, not by engine; the engine appears in the tooltip.
- **Scope**: the mode drives all stretching of the part — the edge stretch (D71), warp markers and Slice gap
  warps (D73), and later D78.
- **Tape**: a mode that does not preserve pitch — speed and pitch change together, as a tape or a sampler.
- **While preparing**: the part keeps playing with its previous mode until the new one is ready, then switches
  without a click; the D71 preparing bar shows progress.
- **D71 latency**: fixed inside D75. D71's prepared stretch plays attacks about 0.18 s late at 200 % (measured in
  D73); every mode must place attacks where the ratio puts them.

## Goal

Choose how a stretched or warped audio part sounds — a string pad stretched to a cut, a percussion loop
warped to the grid, a temp track slowed like a tape — per part, with sensible defaults per track and project.

## Modes

| Name (UI)    | Engine                                  | For                                              |
|--------------|-----------------------------------------|--------------------------------------------------|
| Polyphonic   | Signalsmith Stretch, default preset     | Orchestra, pads, mixes, piano (the default)      |
| Rhythmic     | Signalsmith, attacks kept from the file | Percussion, plucked and spoken material          |
| Light        | Signalsmith Stretch, cheaper preset     | Many long parts, lower CPU and faster preparing  |
| Tape         | Resampling, no pitch preservation       | Varispeed effects and sound design               |

- **Auto** is not a mode but the absence of one: the part (or track) follows the level above. The project's
  default is always a mode, initially **Polyphonic** — what D71 and D73 use today, so existing projects sound
  unchanged.
- Tooltips name the engine and its trade-off (e.g. *Rhythmic — SoundTouch: keeps attacks tight; can sound
  grainy on sustained chords*).
- **Tape** and pitch: at 200 % the part plays an octave lower; the ratio badge shows the pitch shift beside the
  ratio (`200 % · −12 st`).

## Behaviour

### Choosing a mode

- **Part**: the audio part menu gains **Stretch Mode ▸** listing *Auto (Track: Polyphonic)* and the four modes,
  the effective one checked. It applies to every selected audio part; a mixed selection shows no check. The
  audio editor drawer (D73) shows the same choice for the edited part or group.
- **Track**: the track menu gains **Default Stretch Mode ▸**: *Auto (Project: Polyphonic)* and the four modes.
  Shown on tracks that hold or can hold audio (all hybrid tracks).
- **Project**: **Project Stretch Mode ▸** in the File menu (the four modes, no Auto; there is no Project menu).
- Each choice is one undo step (*Set stretch mode*, *Set track stretch mode*, *Set project stretch mode*) and
  marks the project modified.
- A part that is not stretched (100 %, no warp) can still be given a mode: it takes effect when it is stretched.
  Nothing is prepared for it.
- **ARA parts** (D87): the menu row is disabled with the tooltip *This part stretches in its ARA plug-in*. A part
  leaving ARA plays with its effective mode (replacing `plainMode()`).
- **Recording**: unavailable while recording, as D71's stretch.

### Playback and preparing

- Changing a part's effective mode (directly or through a default it follows) re-prepares every affected
  stretched or warped part in the background: the edge stretch through Tracktion's proxy with the new mode, the
  warp through `renderWarp` with the new engine (the warped copy's key includes the mode, so modes do not share
  copies, and D73's unused-copies cleanup removes the old one on save).
- Until a part's new audio is ready, it plays its previous audio; the switch happens at a block boundary with a
  short crossfade (no click), never on the audio thread's initiative to load files.
- Undo of a mode change returns to the previous audio, re-prepared if the old copy is gone.
- Render/mixdown and bounce use each part's effective mode — exactly what plays.

### Timing (D71 latency fix)

- For every mode, an attack at source time *t* in a part stretched by ratio *r* plays at part start + (*t* −
  offset) × *r*, within 1 ms (Tape: within one sample). This covers D71's proxy (currently ~0.18 s late at
  200 %) and D73's warp (already exact for Polyphonic).

### Approved with the mockup

- The mode name shows in a part's name row only when it is not Polyphonic (`Taiko loop · Tape`).
- The audio editor drawer gains a **Stretch** section after Quantize: Mode (a menu button opening the part menu's
  list; *Mixed* for a group with different modes), Stretch (the ratio and warp marker count), the engine line and,
  while preparing, *Preparing <mode>… n of m* with a sweep bar and *Plays <old mode> until ready*. A mode change is
  applied at once (one undo step), not previewed.
- Status row after a default changes: *<Track>: stretch mode <Mode> · n parts preparing, m keep their own mode*,
  *Project stretch mode <Mode> · n parts preparing*, *… · n parts follow it* (their copies were on disk), or
  *… · no stretched part follows it*.

## Commands (D17)

Registered actions, each in Actions/keyboard shortcuts and Commands search, with no default bindings:

- Part: *Stretch Mode: Auto*, *Stretch Mode: Polyphonic*, *… Rhythmic*, *… Light*, *… Tape* (selected audio parts).
- Track: *Track Stretch Mode: Auto*, *… Polyphonic*, *… Rhythmic*, *… Light*, *… Tape* (selected tracks).
- Project: *Project Stretch Mode: Polyphonic*, *… Rhythmic*, *… Light*, *… Tape*.

Menus show live bindings; availability follows the rules above.

## Persistence

- Part: `composerStretchMode` on the clip (`polyphonic`, `rhythmic`, `light`, `tape`; absent = Auto). Track:
  the same property on the track. Project: on the edit. Additive properties — no `.composer` schema bump; a
  project without them opens with Polyphonic everywhere, as today.
- **Revised in implementation** (composer, 2026-11-17: "Un solo renderer nostro"): the part's total edge stretch
  is `composerStretch` on the clip; a plain part plays a copy of its file rendered by our renderer through its
  plan (warp markers, ratio, mode, Rhythmic's attacks) at Tracktion's speed 1. Only ARA parts (live, or dormant
  while their plugin is missing) keep Tracktion's speed ratio, where the plugin (or Tracktion's proxy) stretches.
  A pre-D75 part (no `composerStretch`) adopts its speed ratio once on open, without undo.

## Out

- Rubber Band and élastique (licences); per-part engine parameters (formant preservation, transient sharpness);
  pitch shift without stretch (D78); a different mode for render than for playback.

## Open points (with recommendations)

1. **SoundTouch normal quality**: not offered — Light covers low CPU. Recommendation: four modes as above.
2. **Tape in the warp render**: warp segments resampled at their own ratios change pitch per segment, which sounds
  like a tape whose speed jumps. Recommendation: allow it (it is what Tape means) and say so in the tooltip.
3. **Tape and Slice gaps** (D73): a gap closed by warping the earlier piece longer lowers its pitch.
  Recommendation: Slice gap warps always use Polyphonic on a Tape part, so slicing never retunes notes.

## Acceptance

- Each mode chosen on a part, a track and the project from the menu, the audio editor drawer and Commands search;
  Auto shows what it resolves to; undo/redo restore mode and audio.
- Changing a track or project default re-prepares only parts that follow it; a part with its own mode is untouched.
- A stretched and a warped part in each mode sound as expected (listening); Tape at 200 % sounds an octave lower.
- Attacks land within 1 ms of the ratio's position in every mode, including D71's edge stretch at 50 %, 200 % and
  400 % (measured on rendered audio).
- During re-preparing the part keeps playing its previous audio; the switch has no click (render and listening).
- Save/reopen keeps every mode; a pre-D75 project opens with Polyphonic everywhere; a plain or warped part renders
  identically (a warp's copy keeps its name), a D71-stretched part now places its attacks where the ratio puts
  them (the D71 fix).
- Render/mixdown matches playback for each mode.
- Real-component snapshots compared with the approved mockup.

## Verification plan

- Session checks: mode resolution (part → track → project), persistence, undo, the commands' availability, the
  re-prepare set when a default changes, ARA and recording refusals.
- Render checks: onset positions per mode and ratio (the D73 click-track fixtures), Tape pitch (a sine's
  frequency), a pre-D75 fixture rendering bit-identical, render vs playback.
- Window checks and snapshots for the menus and the drawer row; listening and hand-driven use by the composer.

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

## Resolved points and differences

- **Menu tooltips** (boards 1 and 3): JUCE pop-up menus have no row tooltips. The trade-off text is each command's
  description (Commands search, Actions list), the drawer's engine line and the part tooltip; the ARA row is
  disabled without its reason (the reason is the Stretch Mode command's refusal in the status row).
- **The drawer's Mode** is the kit's text button (centred text with ▾), not the left-aligned field drawn on board 3.
- **While a new copy is prepared** the previous copy plays for every change (mode, markers, ratio). For a ratio
  change it plays at the old time scale until the new copy replaces it (well under a second for a minute of
  audio); D71 played silence there.
- **The switch to a new copy** is D73's source swap and `restartPlayback`; it has not been heard for clicks.
- **A dormant ARA part** (plugin missing) keeps Tracktion's proxy stretch, so it keeps D71's latency.
- **A warped part entering ARA** plays the original through the plugin; its warp markers stay stored, unplayed,
  until it leaves ARA.
- **Light** at 200 % leaves faint echoes of a hard attack about 100 ms either side (above −24 dB); Polyphonic and
  Light smear attacks at 400 %. Rhythmic is the mode for those.
- The board-2 track menu is the real D11 menu with the new submenu after Import Audio….

## Not verified

- Listening in the running app by the composer (each mode on real material, the copy switch).
- Hand-driven use of the menus, the drawer and the commands in the running app.
- An ARA part with Melodyne through the new paths beyond `TransportTests --ara` (which passes with Melodyne here).
- Once in about sixteen runs, under a parallel `ctest -j6`, AudioProcessSession hit Tracktion's debug assertion
  `tracktion_RenderManager.cpp:75` (a finished proxy render found invalid): a D72 reversed part whose stretched copy
  is swapped while Tracktion renders the reversed proxy of the previous copy is the likely path. Not reproduced in
  15 further runs (alone and under load); a debug-only assertion, no failed check.
