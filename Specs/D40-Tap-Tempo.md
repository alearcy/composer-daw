# D40 — Tap tempo

Status: done 2026-10-28; automatic checks below. Composer GUI acceptance reported 2026-10-28
("funziona"). Extends the tempo edit of [D04](D04-Transport.md); precedes
[D41](../TASKS.md) (tap-driven tempo following) and [D42](../TASKS.md) (tempo track).

## Requirement (composer, 2026-10-28)

- Tapping sets the tempo: the result is written to the project like a typed BPM.
- Three tap sources: a `Tap tempo` command with an assignable key, a TAP button in the transport bar,
  and a learned MIDI note or CC.
- One tap is one beat of the meter's denominator at the playhead (a quaver in 6/8, a minim in 2/2);
  the BPM stays expressed in quarter notes, as everywhere else.
- Tapping during playback changes the tempo without stopping the transport.
- One undo step per tap sequence. The TAP button flashes on every tap. No sound.

## Model

- A tap sequence starts at the first tap and ends after a pause longer than 3 s (the slowest tappable
  pulse is 20 per minute). The next tap starts a new sequence.
- From the second tap on, the BPM is the mean of the last four intervals (fewer while the sequence is
  young), converted to quarters: `60 / interval × 4 / denominator`, the denominator read from the
  meter track at the playhead. The result is clamped to 20–300 and rounded to 0.01.
- Each tap from the second on writes that BPM to the tempo segment at the playhead, the same segment the
  BPM field edits. The first write of a sequence opens a `Tap tempo` undo transaction; later writes in
  the sequence join it, so one undo restores the tempo before the sequence. The sequence holds Tracktion's `Edit::UndoTransactionInhibitor` until
  its 3 s pause ends (fix 2026-10-29: the idle undo timer split a sequence tapped with the message loop running).
- Unlike D04's typed tempo, a tap never stops playback. The musical position is preserved: the
  playhead is relocated to the same beat, stopped or playing. While playing, Tracktion rebuilds its
  graph for the new tempo, so the published playhead holds for a few message-loop cycles before it
  moves on (audio continuity not yet verified by listening).
- Tap timestamps come from the source: the hi-res clock at the key press or button press, the MIDI
  message's own timestamp (same clock) for the MIDI trigger, so message-thread delay does not skew it.

## MIDI trigger

- Learned, not typed. `Tap tempo: learn MIDI trigger` arms learning; the next note-on (velocity > 0) or
  CC from any physical MIDI input becomes the trigger; that learning message itself still plays.
  Escape or running the command again cancels.
- The trigger is input device + channel + note number, or input device + channel + CC number. A note
  taps on note-on; a CC taps when its value crosses from below 64 to 64 or above.
- The trigger message (and its note-off) is consumed: it neither sounds, nor monitors, nor records.
  Every other message passes untouched. Consumption uses Tracktion's external-controller path
  (`ControlSurface::wantsMessage` for the trigger only, `eatsAllMessages` false), not a fork of the
  engine.
- `Tap tempo: clear MIDI trigger` removes it. The trigger is an app preference (engine property
  storage), not project data, and survives restart. A missing device keeps the stored trigger inert
  until the device returns.
- The status line confirms learning, the learned trigger and its removal.

## Interface

- A TAP text button sits right of the BPM field in the transport bar, kit-drawn, no new colour: it
  flashes with the accent for 120 ms on every tap from any source. Right-click offers Learn MIDI
  trigger and Clear MIDI trigger, showing the current trigger. The tooltip carries the live binding.
- The BPM field updates on every tap unless it has keyboard focus.

## Commands (Transport category)

All in the Actions list and Commands search, reassignable, menus and tooltips showing live bindings:

- `Tap tempo` — default key Shift+T; available whenever a project is open, including during playback
  and recording; not while a text field has focus.
- `Tap tempo: learn MIDI trigger` — no default key.
- `Tap tempo: clear MIDI trigger` — no default key; available only while a trigger exists.

## Acceptance

- Four taps 0.5 s apart in 4/4 give 120.00 BPM; in 6/8 they give 60.00; in 2/2 they give 240.00.
- A pause over 3 s starts a new sequence; one undo after two sequences restores the tempo between them.
- Tapping during playback leaves the transport running and the beat continuous.
- A learned note taps and does not sound or record on a monitored track; other notes still play.
- The learned trigger survives restart; clearing it stops the taps.

## Out of scope

- Tap-driven tempo following and tempo-map writing over time (D41/D42), audible tap click, typed
  MIDI trigger entry, several triggers, tapping from computer-keyboard MIDI.

## Validation

2026-10-28, Debug build with the paired `.dependencies/tracktion_engine/modules/juce` checkout.

- `rtk cmake --build build-tracktion-matched --parallel 6` succeeded;
  `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` passed 5/5.
- `Tests/TapTempoChecks.h` (Transport): last-four averaging, 3 s reset, backwards clock, clamp;
  120/60/240 BPM for 0.5 s taps in quarter/quaver/minim units; 100 BPM at beat 8 with position kept;
  two sequences undo in two steps; a sequence tapped with the message loop running is one undo step; 6/8 quaver taps; note trigger takes only its note-on/off, taps on
  the message timestamp; CC taps only crossing up through 64; trigger persists, clearing persists;
  hosted-clock playback: tapping keeps the transport playing, beat unchanged, then advancing at 80 BPM,
  one undo.
- `Tests/CommandChecks.h`: 105 actions; the three tap actions are in Commands search; Shift+T shown in
  the TAP tooltip; Clear disabled without a trigger; Tap tempo taps and flashes TAP.
- Native software MIDI (not in ctest): `TransportTests --tap-midi` — learning picks the CoreMIDI
  source's note; four taps 0.4 s apart give 149.68 BPM; the trigger never reaches the monitored
  track's output, another note does; after clearing, the trigger note passes again.
- GUI launch: app starts with TAP right of the BPM field (`UI/.impeccable/review/d40-transport.png`).

Not claimed: GUI gestures (click, right-click menu, flash, Escape), key presses, hardware MIDI,
listening during a tap in playback, Release and Windows.
