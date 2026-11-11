# D39 — Grid: adaptive note value, triplets and dotted values

Status: done 2026-10-28; automatic checks and build recorded below. Composer GUI acceptance
reported 2026-10-28 ("funziona tutto"). Extends [D14](D14-MIDI-Editor-Panel.md)
(snap menu) and [D43](D43-Meter-Track.md) (bars from the meter track); keeps
[D36](D36-Paint-Draw-Length-Memory.md) length memory.

## Requirement (composer, 2026-10-28)

- A grid **Auto** choice: zooming in or out changes the grid value so lines stay readable.
- Fixed values stay absolute across zoom and coincide with the song's bars and beats.
- Triplet and dotted values, for both Auto and fixed grids.
- Piano roll and sequencer.
- Paint/Draw and arrow nudges keep using the remembered length, never the Auto value of the moment.
- The effective Auto value is shown in the snap menu. Every grid action is a command with a key.
- The choice is saved in the project.

## Model

- One project grid setting: `mode` (Free, Auto, Fixed), `value` (1/1, 1/2, 1/4, 1/8, 1/16, 1/32,
  1/64 note, or Bar) and `feel` (straight, triplet ×2/3, dotted ×3/2). Shared by both surfaces.
- Step in quarter-note beats: `4 / denominator × feel`; Bar is the bar length from the meter track at
  that position.
- Grid lines and snap targets restart at every bar start from the meter track, so 1/4 triplets or 1/8
  in 7/8 never drift across bars. Snapping rounds to the nearest target inside the bar.
- Auto resolves per surface from its own zoom: the finest value from 1/64 to Bar, with the chosen feel,
  whose step is at least 16 px wide. Re-resolved on every zoom change; no stored Auto value.
- Free keeps today's behaviour (no snap; lines drawn at 1/16). Alt still bypasses snap in every mode.

## Behaviour

- Piano roll toolbar: the Snap menu lists Libero, Auto, Battuta, 1/1 … 1/64; a second menu beside it
  holds Normale / Terzina / Puntata (a combo box cannot hold two radio groups). In Auto the Snap menu
  reads `Auto · 1/16T` with the live resolved value. Both tooltips carry the live bindings.
- Grid lines finer than 4 px are not drawn; snapping still uses them.
- Sequencer: part move and end resize use the same grid (previously whole beats); Alt bypasses it,
  Free moves freely. The sequencer has a fixed 18 px/beat scale, so Auto resolves to 1/4 there until a
  sequencer zoom exists (D48). Paint keeps its bar-aligned 16-beat parts and no sub-bar lines are
  drawn in the sequencer.
- Choosing a fixed value still seeds Durata as today (D36); Auto and zoom never change Durata or the
  Draw memory. Arrow nudge uses the fixed step, and in Auto the remembered note length.
- Commands (Grid category), all in the Actions list, Commands search and reassignable:
  `Grid: Auto` (G), `Grid: finer` ([), `Grid: coarser` (]), `Grid: triplet` (T toggle),
  `Grid: dotted` (. toggle), `Grid: free` (no default key). Finer/coarser from Auto leave Auto at the
  current resolved value.
- Saved as `composerGridMode`, `composerGridValue`, `composerGridFeel` on the document root at save
  time (like the F03 view state); a missing attribute loads Fixed 1/16 straight. No
  schema bump (optional attribute). Not part of undo history.

## Acceptance

- In Auto, zooming in and out in both surfaces changes the grid, and the menu shows the live value.
- In every fixed value, including triplets, dotted and Bar, lines and snap targets fall on the
  song's bars and beats under 4/4, 7/8 and a mid-song meter change, at any zoom.
- Paint/Draw lengths and nudges are unchanged by zoom in Auto.
- Grid choice survives save/reopen.

## Out of scope

- Triplet/dotted values in the Durata box, swing/groove grids, per-part grids, separate grids per
  surface.

## Validation

2026-10-28, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `rtk cmake --build build-tracktion-matched --parallel 6` succeeded and
  `rtk ctest --test-dir build-tracktion-matched --output-on-failure` passed 5/5.
- `Tests/GridChecks.h`: steps for straight/triplet/dotted/Bar; Auto resolution by pixels per beat;
  1/4 targets and lines restarting at every 7/8 bar; triplet and Bar targets after a mid-song 3/4
  change; Free never snaps; invalid values refused; the setting is not a document edit; save, new and
  reopen; in the piano roll Auto goes 1/16 → 1/64 zooming in and → 1/8 zooming out while the
  remembered note length stays 0.5.
- `Tests/CommandChecks.h`: 102 registered actions; the six grid actions are in Commands search;
  Auto, triplet, coarser and free update the session and both menus, including the live Auto label.
- `Tests/ChromeAndToolsChecks.h`: arrangement end resize snaps to a 1/4 project grid; Alt bypass and
  the existing D32–D37 piano-roll checks still pass with the new grid API.

Not claimed: native gestures, key presses with focus in each surface, VoiceOver, listening, Release
and Windows.
