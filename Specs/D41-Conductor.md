# D41 — Conductor: tap-driven tempo following

Status: implemented 2026-10-29; composer acceptance 2026-10-29 (held-note fix included). Extends [D40](D40-Tap-Tempo.md); precedes D42 (tempo track).

## Requirement (composer interview, 2026-10-28)

- A `Conductor` toggle. While it is on and the transport plays, taps (any D40 source: key, TAP
  button, learned MIDI trigger) make the tempo follow the composer, and the followed tempo is
  written into the project's tempo map as ramps.
- Tempo only, no phase: the BPM follows the taps; the beat is not pulled onto the tap.
- Smoothing as D40: the mean of the last four intervals, one tap per denominator beat.
- Punch and restore: the tapped region replaces the tempo changes that were there; after the last tap
  the tempo that was there before comes back.
- Conductor on and transport stopped (or recording): taps do nothing. MIDI recording is out of scope.

## Model

- A *pass* opens at the first tap during playback. The tapped beat `B` of each tap is the playhead
  rounded to the nearest denominator beat (`4 / denominator` quarters at the playhead). From the second
  tap the D40 averaged BPM is written as a tempo point at `B`; a tap that rounds onto the previous
  point's beat (or before it) updates that point instead.
- Written points form linear ramps (Tracktion curve 0) from one tapped point to the next. While the
  pass is open the last point holds its tempo (step, curve 1) and every original change after the
  first written point is suspended, so the live tempo stays on the last tap.
- The pass closes on: transport stop, a pause over 3 s, the playhead moving back before the last tapped
  beat (loop wrap or seek), Conductor off, or a document change. On close the original changes return
  from one denominator beat after the last tapped point: a restore point there carries the original
  tempo at that beat (step), and the original changes after it come back unchanged. Original changes
  inside the tapped region stay replaced.
- One undo step per pass ("Conductor"); a loop wrap closes the pass, so the next cycle is a new pass
  that rewrites the same region.
- The pass holds Tracktion's `Edit::UndoTransactionInhibitor`, so the idle undo timer cannot split it.
- Every rewrite keeps parts on their beats (Tracktion's edit remapper). While playing, the transport is
  not relocated (a relocate re-strikes every held note), so the playhead keeps its time and may move
  by a fraction of a beat; stopped, it keeps its beat.
- Pure arithmetic in `Source/Conductor.h`; the session applies the resulting map to `Edit::tempoSequence`.

## Interface

- A `COND` text button right of TAP in the transport bar, kit-drawn, accent when on, no new colour.
  The tooltip carries the live binding. Off at launch; not saved with the project.

## Commands (Transport category)

- `Conductor` — toggle, no default key, available whenever a project is open, not while a text field
  has focus. In the Actions list and Commands search, reassignable.

## Acceptance

- Over a 120 BPM project, Conductor on, taps 0.5 s apart from beat 4 then 0.4 s apart: tempo points
  ramp from 120 towards 150, the transport keeps playing, one undo removes the pass.
- After the pass, the tempo one beat after the last tapped point is the original again; original
  changes after it are intact, those inside the tapped region are gone.
- Conductor on and stopped: a tap leaves the tempo unchanged. Conductor off: D40 behaviour.
- A loop wrap closes the pass; the next cycle opens a new undo step.

## Out of scope

- Phase alignment, MIDI recording while conducting, configurable smoothing, drawing or editing the
  tempo points (D42), saving the Conductor state.

## Validation

2026-10-29, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `rtk cmake --build build-tracktion-matched --parallel 6` succeeded;
  `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 5/5.
- `Tests/ConductorChecks.h` (Transport): tap on the last beat updates it; open pass ramps and holds,
  suspending later changes; closing restores the original tempo and keeps later changes; restore inside
  a ramp keeps ramping; linear ramps read in beats. Hosted playback: stopped taps change nothing; taps
  at beats 5, 6, 7 give `120@0, 100@5.5, 150@6 ramp, 120@7` with the transport running; a pause over
  3 s closes the pass with the restore at beat 8 and `90@40` back; stop closes a second pass; each pass
  is one undo step.
- `Tests/CommandChecks.h`: 106 actions; Conductor in Commands search, COND tooltip names it, the
  command toggles session and button.
- GUI launch: COND right of TAP (`UI/.impeccable/review/d41-transport.png`).

- 2026-10-29 fix (composer report: a held note re-struck on every tap): `checkConductorHeldNote`
  plays one 48-beat note through a hosted test instrument and taps five times; one note-on.

Not claimed: GUI gestures and key presses, the loop-wrap close in a live loop (condition covered only
by code path), MIDI hardware taps, listening to ramps during playback, Release and Windows.
