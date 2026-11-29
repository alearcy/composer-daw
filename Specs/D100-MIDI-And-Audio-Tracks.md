# D100 — MIDI tracks and audio tracks

## Status

CLOSED 2026-11-13 — user acceptance after listening and hand-driven checks: "fatte verifiche e funziona tutto". Spec and mockup approved 2026-11-11 ("Approvo, fai il mockup"; "Approvo tutto"). Requested 2026-11-11 to replace the
single "Audio/MIDI" track whose input type had to be set by hand. Interview 2026-11-11: a first draft with
typeless tracks and two simultaneous inputs was rejected because monitoring became ambiguous. Decision: two track
kinds. A MIDI track has the instrument slot and can also play audio parts beside the instrument; an audio track
is audio only. Audio never enters the instrument. Extends [D08](D08-Hybrid-Instruments.md),
[D24](D24-Audio-Input.md), [D19](D19-Track-Controls.md) and [D93](D93-Track-Creation.md).

## Problem

Every musical track is one "Audio/MIDI" track with a MIDI input, an audio input and two monitoring switches. The
user must configure inputs to make it behave as an instrument or an audio track. Separately, a hosted instrument
processes the track buffer in place with dry level 0, so an audio part on an instrument track is expected to be
replaced by the instrument output (to confirm with a fixture as the first implementation step).

## Scope

- **Two kinds, chosen at creation.** Both remain Tracktion `AudioTrack`s with the `hybrid` routing role; the
  kind is one saved property of the track state. No conversion between kinds in this task.
- **MIDI track.** Instrument slot, MIDI input, MIDI monitoring, MIDI recording: all as today. It has no audio
  input and no audio monitoring. It accepts MIDI parts and audio parts.
- **Audio parts on a MIDI track.** They bypass the instrument, join its output before the first audio effect,
  and go through the track FX, fader, sends and output. This is the path that a bounce in place (D82) will use
  to put the rendered audio on the same track, where it can then be reversed (D72).
- **Audio track.** Audio input and audio monitoring as in D24, audio parts only. No instrument slot, no MIDI
  input, no MIDI parts; dropping or pasting a MIDI part on it is refused with a visible reason. Its monitor
  button is the audio monitoring switch, so each track has exactly one monitor button.
- **Mono and stereo are automatic (approved 2026-11-11).** There is no mono or stereo track kind and no such
  choice at creation or in Add Multiple Tracks. Every track is stereo internally. The selected input decides
  what comes in: a mono source is centred and placed with pan, a stereo pair stays stereo (D24). Audio parts
  keep their file's channel count, and mono and stereo parts may share a track. Forcing a mono chain is a
  non-goal.
- **Header.** `In` names the one input of that kind. Controls that do not apply to a kind are not shown
  (instrument slot, inline note editing and note lanes on audio tracks; audio input commands on MIDI tracks).
  Kind-specific commands are unavailable, not hidden, in Commands search.
- **FX racks per kind ([D59](D59-FX-Composer.md)).** A MIDI track keeps the Plugin slot, instrument racks and
  MIDI nodes, followed by insert racks. An audio track has insert racks only: no Plugin slot, no instrument
  rack, no MIDI nodes or MIDI effects, and its rack and plugin menus list audio effects only. An instrument
  rack preset or an instrument dropped on an audio track is refused with a visible reason. On a MIDI track,
  audio parts bypass the whole Plugin slot (instrument or instrument rack) and enter at the first insert.
- **Creation commands.** `New Audio/MIDI Track` is replaced by `New MIDI Track` and `New Audio Track`, both
  registry commands with assignable keystrokes and live bindings in the `Tracks` menu. Add Multiple Tracks
  lists MIDI, Audio, FX and Bus; the instrument choice applies to MIDI only. Default names stay `Track N`.
- **Empty-space gestures**, in the sequencer track column and in the mixer: double-click creates a MIDI track
  (was Audio/MIDI); Cmd+click creates an audio track. Replaces the D93 double-click rule.
- **Empty-space context menu**, in the sequencer track column and in the mixer: `New MIDI Track`,
  `New Audio Track`, `New FX Track`, `New Bus Track`, `New Folder`, `Add Multiple Tracks…`. Every item is the
  existing or new registry command and shows its live binding; nothing is menu-only.
- **Existing projects.** On open, a track becomes an audio track only if it has an audio input selected and has
  no instrument and no MIDI parts; every other track becomes a MIDI track. A MIDI track that had an audio input
  keeps the saved route in its state, inactive and not monitored, so nothing is lost and older builds still
  read the file.

## Non-goals

Audio import, waveform display and editing ([D05](D05-Audio-Editing.md)); audio recording (D106) and takes (D76);
bounce in place (D82) and reverse (D72) themselves; audio into the instrument; track-to-track audio input;
converting a track's kind; automatic monitoring (D67).

## Design

The two headers, the FX Racks tab of an audio track, the empty-space context menu, the `Tracks` menu and the
Add Multiple Tracks type list need a mockup prepared in Claude Design
and approved before implementation, per `UI/Library/`.

Mockup, approved as drawn by the user on 2026-11-11 (including Cmd+click as a single click): https://claude.ai/artifact/MwMLU7JLs3d2ukmhKGMRqK — boards 1 (track
headers), 2 (empty-space gestures and context menu), 3 (FX Racks per kind), 4 (Tracks menu and Add Multiple
Tracks). The boards propose two kit glyphs, `trackMidi` and `trackAudio`, leading the track name in `secondary`.
The existing header and dialog layouts were drawn from the code's control list, not from a snapshot.

Still open, to settle at the start of implementation: whether the mixer's FX/bus dock takes the menu and the
gestures (default: no, as in D93), whether a `New Folder` registry command already exists, and whether
Cmd+click on empty space collides with an existing selection gesture.

## Engineering notes

- Prefer Tracktion's own mechanisms for the bypass: the instrument's dry level sums the pre-instrument buffer
  without a new graph node. Verify that it stays sample aligned with the instrument's reported latency (D38);
  if it does not, use a parallel path with PDC instead.
- No allocation, lock or I/O is added to the audio callback.
- This touches real-time signal flow and project compatibility: high-reasoning review is required.

## Acceptance

- Automated: a fixture MIDI track with an instrument, a MIDI part and an audio part renders both, level and
  latency aligned, through the track FX. An audio track rejects instruments, instrument racks, MIDI nodes and
  MIDI parts. Double-click, Cmd+click and each context-menu item create the right kind in both views. Migration of older
  projects follows the rule above and round-trips; undo/redo and save/reopen are covered. Both creation
  commands are in the registry, Commands search and Actions.
- GUI: both headers at compact and large track heights match the approved mockup in a real-component snapshot.
- Listening: an audio track monitors its input; a MIDI track plays its instrument. Listening to an audio part
  on a MIDI track needs D05 import; until then that case rests on the fixture.

## Resolved points and differences from the mockup

- The mixer's FX/bus dock takes neither the menu nor the gestures (the default).
- `New Folder` is the existing folder command ("Group tracks in folder"): it groups the selection and is
  unavailable with none. No second folder command.
- Cmd+click on empty space collided with nothing: empty space had no single-click gesture in either view.
- The audio track's record button stays in its column, as drawn, but is unavailable ("Audio recording is not
  available yet") until audio recording exists (D106); Record Enable is listed unavailable in its menu.
- Compact rows keep today's control columns (the mockup's M, S, ··· row was drawn from the control list);
  the notes glyph shows on MIDI rows when the header width keeps its column, as before.
- The disabled Instrument row of Add Multiple Tracks says "MIDI tracks only" in its tooltip, not in the field.
- The channel strip keeps its "FX 1: <instrument>" slot label (not on the boards).

## Evidence

[History and evidence](../Evidence/D100-MIDI-And-Audio-Tracks.md).
