# D77 — Gain-trim automation with live waveform resizing

Status: CLOSED 2026-11-19 — automated render, UI and full ctest checks pass; composer acceptance after the hand checks
and listening: "Ascolto ok, chiudi D77". Spec approved 2026-11-19 ("Approvo, fai il mockup"), including the three open points with their
recommendations. Mockup (Claude Design, approved 2026-11-19, "Approvo tutto"): https://claude.ai/artifact/N8Nar147QgKg46vieC4Hup —
board 1 gain lines on the arrangement (curve, flat part-gain line, fade, MIDI part without a line, the tool-row
Gain lines toggle), board 2 gestures (point drag, flat-line part gain, +24 dB clamp, split, reverse, missing media),
board 3 the Part Gain call-out, part and View menus and Commands search, board 4 the audio editor lanes.
The board's additions are part of the approval: a **Gain lines** glyph toggle in the arrangement tool row (the
Show Gain Lines command, lit `accent` while on), and the Part Gain call-out applies live with no buttons.
Builds on [D72](D72-Strip-Silence-Normalise-Reverse.md) (part gain, the name-row gain badge, Reset Part Gain),
[D61](D61-Automation-Lanes.md) (point, bend, segment, marquee and Shape editing), [D70](D70-Fades-And-Crossfades.md)
(fades), [D71](D71-Part-Edge-Time-Stretch.md) (stretch), [D76](D76-Audio-Takes.md) (take hosts and comp segments),
[D05](D05-Audio-Editing.md) (audio parts, the waveform, the audio editor) and [D17](D17-Commands-And-Keybindings.md)
(commands).

## Interview (2026-11-19)

- **Where the curve lives**: on the audio part (clip gain, Pro Tools/Cubase model). It moves, copies, splits and
  deletes with the part, adds to the part gain (D72 Normalise) and plays before the track fader. No track lane.
- **Where it is edited**: a gain line drawn over the waveform, shown by a toggle, editable in the arrangement and
  in the audio editor. The waveform resizes live while a point or segment is dragged.
- **Manual part gain** (deferred by D72): a value slider in a part call-out, and a vertical drag of the line while
  the part has no points. The D72 badge stays.
- **Range and editing**: −∞ … +24 dB; D61 editing (points, bends, segment drag, marquee, Shape tool, Alt bypasses
  snap) on a dB scale.
- **Fades**: stay D70 objects with their handles; the curve is a separate stage and the two multiply.
- **Stretch and reverse**: points are anchored to the audio material, so they stretch with D71 and mirror with
  Reverse — a lowered syllable stays lowered.
- **Takes**: one curve on the comp host part, over the comp; switching takes leaves it unchanged.
- **Acceptance**: automated render checks, listening, a real-component snapshot against the mockup, and
  save/reopen with undo/redo.

## Goal

Ride the level inside an audio part — tame a loud breath, lift a soft phrase of a solo, duck a temp-track hit under
dialogue — where the audio is, seeing the waveform change as the level is drawn, without a mixer lane that ignores
the part when it moves.

## Behaviour

### The gain line

- **Show Gain Lines** (view toggle, arrangement-wide, remembered with the project's view state) draws one line over
  every audio part: the total level the part plays at, part gain plus curve, on a dB scale over the part height
  (0 dB at about 70 % of the height, +24 dB at the top, −∞ at the bottom; exact law in the mockup). The audio
  editor always shows the line of its part.
- A part with no points shows a flat line at its part gain. Points draw as D61 points (hollow when unselected,
  oxblood when selected), bends as hollow mid-segment circles.
- The line and its points are hit-tested before the part body only while Show Gain Lines is on (arrangement) or
  always (audio editor); elsewhere on the part, part gestures work as before.
- **Live waveform**: the waveform draws scaled by the curve at every pixel (and by the part gain, as D72), and
  follows a drag every frame. Fades still draw as D70 draws them, on top.

### Editing

- Editing is D61's on the line, on a dB scale: click with Draw adds a point, drag moves points (Alt bypasses snap,
  ⇧ constrains to one axis), bend handles, drag a segment vertically to move both ends, marquee selection, cut,
  copy, paste, duplicate and delete of points, Paint and Erase, the Shape tool, double-click a point to type its
  level (dB) and position. A gesture is one undo step: *Edit gain curve*.
- **Part gain**: with no points, dragging the flat line vertically changes the part gain (one undo step, *Change
  part gain*), the D72 badge updating live. With points, a segment drag moves its points (D61); the part gain is
  then changed in the call-out.
- **Part Gain…** opens a call-out anchored to the part with a value slider (−100 … +24 dB, the D72 clamp; drag,
  ⇧-drag fine, double-click the value to type it, double-click the travel to reset to 0 dB). It applies to every
  selected audio part, relative when they differ (the slider shows the first part's value and moves all by the same
  amount). One undo step on release.
- **Reset Gain Curve** removes every point of each selected audio part, one undo step. D72's Reset Part Gain is
  unchanged (it resets the part gain only).
- The curve range is −∞ … +24 dB relative to the part gain; the total is clamped to +24 dB (the line stops at the
  top and the readout says so).

### Carried with the part

- Points are stored on the audio material's own time (the source file's seconds), so:
  - Move, copy, paste and duplicate carry them unchanged.
  - **Trim** hides points outside the visible region and reveals them again when trimmed back; the level at a trim
    edge is the curve's value there.
  - **Split** gives each piece its points; the curve's value at the cut is kept as a point on both sides.
  - **Stretch** (D71) maps them with the part's warp, so they stay on the same audio.
  - **Reverse** (D72) mirrors them inside the region.
  - **Strip silence** (D72) pieces keep the points of their range.
- **Takes** (D76): the curve belongs to the take host; every comp segment plays its slice of it. Changing the comp,
  slip or take does not change the curve. New take on parts with curves keeps the host's (the first part's) curve.
- **Fades** multiply with the curve; a crossfade's two sides each play their own part's curve.
- **ARA** (D87) parts: the curve applies after the ARA plugin's output, like the part gain.

### Availability

- Editing needs an online (not missing) audio part and no recording on its track. Editing works during playback;
  the change is heard immediately (no proxy render). Missing parts show their line greyed and refuse edits.
- MIDI parts never show a gain line.

### Commands

Registered in the shared registry (category Arrangement), listed in Actions and Commands search, user-assignable
keystrokes, live bindings in menus and tooltips: **Show Gain Lines** (toggle, no default binding), **Part Gain…**,
**Reset Gain Curve**. The audio part menu lists Part Gain… and Reset Gain Curve after Reset Part Gain; the
arrangement's View menu lists Show Gain Lines.

## Architecture

- **Model** (pure, testable): `GainCurve` — points `{sourceSeconds, dB, bend}` plus the mapping to the part's
  timeline seconds through its offset, warp map (D71) and reverse flag, the value at a time, and the split and
  slice operations. Stored on the part's Tracktion clip state as a child tree, so undo, copy and save are
  Tracktion's.
- **Playback**: the curve is realised as a sample-accurate gain stage in the clip's own plugin list (rendered from
  the model whenever the curve, trims, warp or reverse change, on the message thread). Tracktion's VolumeAndPan
  stops at +6 dB, so the implementation either moves the curve's maximum into the clip's `dbGain` and plays the
  remainder (≤ 0 dB) through VolumeAndPan's volume curve, or adds a small native gain plugin; the first step is a
  probe that measures both against a render. Comp segments receive their slice of the host's curve. Nothing
  allocates or locks on the audio thread beyond Tracktion's own automation reads.
- **UI**: the line and the scaled waveform reuse the D72 gain drawing and the D61 lane drawing and hit-testing
  (moved into the kit if not yet shared); the call-out reuses D72's call-out and value slider.
- **Persistence**: a `GAINCURVE` child under the clip. A document without it opens unchanged; older builds ignore
  it (the part plays at its part gain). Belongs to the "automation and performance" schema bump if one is still
  open; otherwise no bump is needed because the child is optional.

## Acceptance

1. Render checks (`TransportTests`): a part with points renders the expected level at each point and between
   points (linear and bent), with part gain, with fades, stretched, reversed, split, trimmed, and as a comp
   (two segments); the +24 dB clamp holds; no discontinuity at points (max sample step bound).
2. Save/reopen and undo/redo round-trip every case of 1.
3. Commands appear in Actions and Commands search with assignable keystrokes and live menu bindings.
4. A real-component snapshot of the gain line, a drag in progress and the call-out compared to the approved mockup.
5. Listening (composer): drawing over a sustained cello and a vocal phrase during playback is immediate and
   click-free.

## Out of scope

Track-level trim lanes, gain curves on MIDI parts, a gain curve per take, destructive gain, recording the curve
from a fader in real time (D62 modes), clip-gain-to-track-automation conversion.

## Open points (recommendations)

1. **Show Gain Lines default**: off in the arrangement (the parts stay clean), always on in the audio editor.
   Recommended.
2. **dB scale of the line**: the mixer fader law (0 dB near 70 % of the height), so the line reads like the fader.
   Recommended.
3. **Relative Part Gain… on a mixed selection**: moves every part by the same amount (keeps relative levels).
   Recommended; the alternative sets them all to one value.

## Later decisions

Decisions taken during feedback. Where they differ from the text above, they win.

- Show Gain Lines is a `gainLine` glyph right after Paint. In the audio editor the line follows its own "Gain lines" button at the foot of each lane's label column; Cmd-click adds a point, Alt-click removes one.

## Evidence

[History and evidence](../Evidence/D77-Gain-Trim-Automation.md).
