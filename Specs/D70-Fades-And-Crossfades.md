# D70 — Fades and crossfades

Status: CLOSED 2026-11-13 — automated session, window and render checks and real-component snapshots pass;
user acceptance after the hand-driven checks and the follow-up fixes: "Funziona, fai il commit", then
"Sì, chiudi D70". Interview 2026-11-13; spec approved 2026-11-13
("Approvo, fai il mockup"), including the open points below; mockup approved 2026-11-13 ("Approvo tutto").
Builds on [D05](D05-Audio-Editing.md) (audio parts, the left and right trim bands, split), [D34](D34-Part-Resize.md)
(edge resize), [D92](D92-Scissors.md) (split), [D16](D16-Part-Context-Menu.md) (part menu),
[D96](D96-Settings-Window.md) (Settings window) and [D17](D17-Commands-And-Keybindings.md) (commands).
Mockup (Claude Design, approved 2026-11-13, "Approvo tutto", with the 12-px name inset and the dashed end of a
summed overlap): https://claude.ai/artifact/8cNxVaNrXFtBMAjsB4rSW2 — board 1 fades and
crossfades on audio parts (handles, drag readout, Cmd snap, the four shapes and the Option-drag chip, Equal power
and Equal gain crossfades, a removed crossfade, a missing part with fades), board 2 the audio part menu, Commands
search and Settings › Editing.

## Goal

Shape the start and end of audio parts and join overlapping audio parts without clicks, with the gestures a film
composer expects from Logic or Cubase. Audio parts only: MIDI parts have no fades. An audio part on a MIDI track
(D100) fades like one on an audio track.

## Behaviour

### Fades

- Every audio part has a **fade in** and a **fade out**, both zero by default. A fade is drawn over the part as
  a curve from the edge to the fade's length, the audio outside the curve dimmed.
- **Handle**: a small square inside each top corner of the part, under the name row's height, shown on hover
  and on a selected part. It sits inside the D05 trim band's height but above it, so the corner's handle
  fades and the rest of the edge band still trims. Dragging the handle towards the centre sets the fade's
  length; dragging it back to the edge removes it. A readout chip shows the length while dragging
  (`s.sss s`, the D05 trim readout's style). One gesture = one undo step.
- **Snap**: free by default (audio parts are locked to absolute time); holding **Cmd** snaps the fade's end to
  the adaptive grid (D39).
- **Limits**: a fade never exceeds its part; fade in + fade out never exceed the part's length (the dragged
  fade stops at the other one). Trimming or splitting a part shortens a fade that no longer fits.
- **Split** (D92, Split at playhead): the left piece keeps the fade in, the right piece keeps the fade out; the
  cut edges get no fade.
- **Curve shapes**: Linear, Convex, Concave, S-curve. A new fade is Convex. **Option + vertical drag** on the
  fade's curve (or its handle) steps through the four shapes, the curve redrawing live; release commits one undo
  step. The part's context menu lists *Fade in shape* and *Fade out shape*, each with the four shapes ticked,
  on a part that has that fade.

### Crossfades

- When an edit makes two audio parts on the same track overlap (move, edge resize or trim, paste, duplicate,
  import, the Crossfade command), the overlap becomes a **crossfade** automatically: the earlier part fades out
  and the later part fades in across exactly the overlap. Its length is always the overlap; it changes only by
  moving or trimming the parts' edges.
- **Shapes**: Equal power (default) and Equal gain. Option + vertical drag on the crossfade toggles between them;
  the context menu of either part lists *Crossfade shape* with both, ticked.
- Drawn as one X-shaped pair of curves over the overlap, the later part's audio on top.
- **Removing** a crossfade (Remove Fades) leaves the overlap in place and both parts sound summed there, as
  before D70. A later edit that changes that overlap turns the crossfade back on.
- When the overlap ends (the parts are moved apart), the fades that formed the crossfade are removed from both
  edges. A part's own drawn fade on that edge, replaced when the overlap formed, is not restored (undo restores
  it).
- More than two audio parts overlapping at one point: each adjacent pair crossfades by its own overlap; a part
  entirely inside another is summed and gets no crossfade.
- An overlap between an audio part and a MIDI part on a MIDI track is not a crossfade: they play side by side,
  as in D100.

### Anti-click edge fades (Settings)

- **Settings › Editing** gets a toggle, *Anti-click fades on audio parts*, off by default, with the caption
  "Adds a 5 ms fade to every audio part edge that has no fade." It is an application setting: it never dirties a
  document, never enters the undo history, and is not saved in the project. It applies to playback and render
  at once, is not drawn, and never changes the length a drawn fade shows.

### Commands

Registered in the shared registry, listed in Actions and Commands search, with a user-assignable keystroke and no
default binding. Available when at least one selected part is an audio part (or as stated).

- **Fade In to Playhead**: on each selected audio part the playhead is inside, the fade in runs from the part's
  start to the playhead (the fade out shortens if needed).
- **Fade Out from Playhead**: likewise, from the playhead to the part's end.
- **Remove Fades**: removes the fade in, fade out and crossfades of the selected audio parts.
- **Crossfade Selected Parts**: for each pair of selected audio parts on one track that touch or overlap, makes
  a crossfade. Touching parts are extended over each other by 10 ms each way around the boundary (a 20 ms
  crossfade), using the audio each file has beyond its edge; if a file has less, the crossfade uses what there
  is; if neither has any, the pair is refused with "No audio beyond the edge to crossfade". A pair with a gap is
  refused with "The parts do not touch". Already-overlapping pairs get their crossfade back on. One undo step.
- **Fade In Shape: Linear / Convex / Concave / S-curve**, **Fade Out Shape: Linear / Convex / Concave /
  S-curve** (eight commands), **Crossfade Shape: Equal Power / Equal Gain** (two): set the shape on the selected
  audio parts that have that fade or crossfade.
- **Anti-click Fades**: toggles the Settings checkbox (a checkbox invokes a registry command, per the library),
  available always.

## Edge cases

- Undo/redo restores lengths and shapes exactly. A refused command leaves no history step.
- A missing audio part (D05) keeps its fades and shows them; it plays silence.
- Copy, paste and duplicate carry the fades and shapes.
- Changing the tempo does not move a fade: fades are in seconds, like the audio parts (D05).
- Save and reopen keep every fade, shape and crossfade. Projects saved before D70 open with no fades, and their
  existing overlaps stay summed until an edit changes them.
- Waveform zoom (D05) scales the waveform only, never the fade curves.

## Acceptance

- Drag a fade in and a fade out on an audio part, change their shapes with Option-drag and from the menu, undo
  and redo; the render follows each shape (sample-checked against the curve).
- Move a part over another on the same track: the overlap crossfades with equal power, the summed level stays
  steady through the crossfade on correlated material for Equal gain and on uncorrelated material for Equal
  power; remove it and the overlap sums; move them apart and the crossfade is gone.
- Crossfade Selected Parts on two parts split from one file plays without a click and without a level dip.
- With the anti-click setting on, a hard split of a sine renders without a step at the cut; off, the render is
  sample-identical to D05.
- Save, reopen and find every fade, shape and crossfade intact.
- Every command is in the registry, Actions and Commands search, with an assignable keystroke and correct
  availability.

## Out of scope

Fades on MIDI parts, fades that bend in more than one dimension (curve tension), a crossfade editor window,
crossfades across tracks, fades as gain automation (D77), time-stretched fades, audio take comping crossfades
(D76).

## Points approved with the spec

- The Crossfade Selected Parts length (20 ms) and the anti-click length (5 ms) are fixed values, not settings.
- A part's drawn fade that a crossfade replaced is not restored when the parts move apart.

## Implementation

- `Source/ProjectSessionFades.cpp`: a fade is Tracktion's own clip fade (`fadeIn`/`fadeOut` in seconds and their
  `AudioFadeCurve` types), so playback, render, copy, paste, split and save carry it; `writeFades` sets both
  without Tracktion's proportional rescale. A crossfade is the pair of fades two overlapping audio parts get
  across exactly their overlap (Tracktion's `autoCrossfade` stays off). Each part remembers the overlap it last
  crossfaded at its start and end (`composerCrossfadeIn`/`composerCrossfadeOut`); `reconcileCrossfades()` runs
  inside the undo step of every edit that can change an overlap (move, resize, left trim, paste, duplicate,
  delete, split, import, the arrangement-block edits, Crossfade Selected Parts): a new or changed overlap
  crossfades (a new one at Equal power, Convex on both sides; a changed one keeps its shape), an unchanged one
  is left as it is (a removed crossfade keeps summing), an ended one takes its fades away. `adoptCrossfades()`
  marks the overlaps a document opens with as remembered, with no undo step and no modified flag, so a document
  from before D70 keeps summing them. Equal power = Convex on both sides, Equal gain = Linear.
- Anti-click: `Source/AudioFades.h` holds the application setting (engine property `antiClickAudioFades`) as an
  atomic read by the build-local Tracktion playback TU: `cmake/TracktionMidiSafety.cmake` replaces the two fade
  reads of `createFadeNodeForClip` with `composer::audioFades::played(...)`, which gives an edge without a
  fade 5 ms. Changing it restarts the playback graph; renders build their own graph and follow it.
- `Source/Arrangement.cpp` (timeline): `fadeLayout`, `paintFades` (curves, dimming, the crossfade X, the
  dashed end of a summed overlap, handles), `fadeHandleAt`, `fadeShapeAt`, the fade and shape gestures and
  `paintFadeOverlay` (readout, shape chip, grid line, crossfade hover chip); the audio part menu rows.
- Commands (fifteen, registry with assignable keys, no defaults): Fade In to Playhead, Fade Out from Playhead,
  Remove Fades, Crossfade Selected Parts, the eight Fade In/Out Shape commands, Crossfade Shape: Equal Power /
  Equal Gain (category Arrangement), Anti-click Fades (Settings), which the Settings › Editing checkbox runs.

## Resolved points and differences from the mockup

- Anti-click Fades is a fifteenth command: the library's checkbox rule says a checkbox runs a registry command.
- A crossfade's Option-drag sets that crossfade only; the Crossfade Shape commands set every crossfade of the
  selected parts.
- Crossfade Selected Parts refuses the whole command, with no history, when any selected pair has a gap, lies
  inside another part, or has no audio beyond its edges; it does not do the valid pairs alone.
- The playhead commands skip an edge that is part of a crossfade (its length is the overlap).
- A fade handle's drag follows the pointer's travel from the press, so grabbing a corner does not jump the fade.
- Follow-up after the composer's first hand checks (2026-11-13): "quando faccio drag up col mouse e tasto
  modificatore per cambiare il fade, mi esce una finestrina [...] la stessa cosa devo vedere con il crossfade" and
  "vorrei vedere che si disegna in tempo reale appena le due parti convergono [...] e deve sparire in realtime".
  The crossfade's Option-drag target and hover now look at every part under the pointer (the later part may
  come first in the track's order), the shape chip moves inside the part's top on the first visible row (above
  it was under the band and clipped), the overlap paints over both parts, and a move drag previews the fades the
  move would leave (`ProjectSession::audioPartMoved`, the same overlap and crossfade rule the move's
  reconciliation writes).
- The app's arrangement zoom in the snapshots is narrower than the boards' 80 px per bar; the geometry is the
  same.

## Validation (2026-11-13)

- **Automated:** `rtk proxy cmake --build build-tracktion-matched -j8`; `rtk proxy ctest -j4` in
  `build-tracktion-matched`: 23/23 passed; `build-style-kit` 1/1.
  - `AudioFadesSession` (`ProjectSessionTests --audio-fades`, fails on any JUCE assertion): a fade's length and
    Convex default; the fade out stops at the fade in; one undo step per fade and per shape; shapes per edge and
    the menu's shared shape; no crossfade shape without a crossfade and none but Equal power/gain; a fade dragged
    back is gone; Fade In to Playhead (the fade out shortens), Fade Out from Playhead, refused outside the
    parts; Remove Fades and its refusal; a split keeps each piece's outer fade, the cut edges none; Crossfade
    Selected Parts extends touching pieces 10 ms each way into a 20 ms Equal power crossfade, leaves the outer
    fades, one undo step; a crossfaded edge refuses a fade of its own; a move changes the crossfade with the
    overlap; Equal gain on both sides; Remove Fades leaves the overlap summing; an edit that keeps the overlap
    keeps it summing, one that changes it crossfades again at its shape; moved apart, the fades go from both;
    one part and a gap are refused; a left trim shortens the crossfade; deleting a part ends it; a paste carries
    the fades but not the side of a crossfade; a part inside another does not crossfade; save and reopen keep
    every fade, shape and crossfade and opening is no edit; a document from before D70 opens with its overlap
    summed and unmodified, and an edit then crossfades it; the anti-click setting is no undo step and does not
    modify the document.
  - `AudioFadesUI` (`ProjectSessionTests --audio-fades-ui [folder]`): a handle in each top corner, the edge
    below still trims; a fade in dragged to 1.4 s with its preview, Convex, one undo step; with Cmd the fade
    out starts on a grid line; Option + drag on the curve (not the audio under it) steps Convex → Concave and
    three steps down wrap to S-curve, one undo step; the target follows the redrawn curve; the part menu ticks
    Concave under Fade In Shape (its row the registry command) and disables Crossfade Shape; Fade In to Playhead
    through the registry; an overlap crossfades; Option-drag on a crossfade sets both sides to Equal gain; a
    crossfaded edge has no handle; a move drag shows a changed overlap crossfaded with nothing committed,
    dragged apart the crossfade is gone before the release, overlapping from the other side it forms on the
    later part, and the release commits what was drawn; with that part first in the track's order its crossfade
    is still the Option-drag target with the shape chip above the part; Settings search finds Anti-click fades in Editing; the checkbox turns it on
    without modifying the document; the command turns it off.
  - `AudioFadesPlayback` (`TransportTests --audio-fades`, fails on any JUCE assertion): on a constant file each
    of the four shapes, in and out, follows Tracktion's curve within 2·10⁻³; full level between the fades;
    removed fades render sample-identically to the plain part; Equal power puts both sides at −3 dB in the
    middle; Equal gain keeps correlated material level; a removed crossfade sums; Crossfade Selected Parts on a
    split never dips and has no step; anti-click ramps both edges over 5 ms, and off the render is
    sample-identical to before.
  - Updated: `CommandChecks` counts 460 actions; the D05 audio part menu lists the D70 rows; the D96 "click"
    search also finds Anti-click fades.
- **Real-component snapshots** (`UI/Library/snapshots/`): `fade-drag.png`, `fade-shape.png`, `crossfades.png`,
  `crossfade-move.png` (mid-drag), `settings-anti-click.png`, compared with boards 1–2. The part menu was checked by its rows, not snapshotted.
- **App:** the Debug app built and launched with `open -n`; its process was verified. No gesture was driven by
  hand.
- **User checks:** the composer drove the gestures in the running app, asked for the two follow-up fixes
  (crossfade shape chip, live crossfade while moving) and accepted them: "Funziona, fai il commit"; closed with
  "Sì, chiudi D70".

## Risks

- Real-time and persistence: fades are Tracktion's clip state, built into the graph on the message thread; the
  anti-click flag is an atomic read only while a graph is built. The crossfade memory is two clip properties
  written inside the edit's undo step; a document opened in another Tracktion host plays the same fades.
- `parts()` and painting ask each audio part for its overlaps (linear in the track's audio parts), so a track
  with very many audio parts costs quadratic work per paint.
