# D68 — Split a chord into one track per note · evidence

[Specification](../Specs/D68-Split-Chord-To-Tracks.md)

## Implementation

- Pure assignment `chord::splitVoices` in `Source/ChordNotes.h`; session `voicesToSplit`,
  `splitIntoVoiceTracks`, `chordVoiceCount`, `writeChordsToVoiceTracks` in
  `Source/ProjectSessionChords.cpp`; the setting `WriteSettings::trackPerVoice` is saved as
  `composerChordTrackPerVoice`. Command `command::splitChordIntoTracks` (`MainCommands.cpp`), flow
  and alert in `MainComponent::splitChordIntoTracks`, part-menu action 7 in `Arrangement::partMenu`,
  checkbox in `ChordWriteDialog.h` (dialog 640 × 498). Library: `UI/Library/views/chord-lane.md`,
  `UI/Library/snapshots/chord-write-dialog.png` regenerated from the real component.
- A new voice track is inserted before the master when there is no source track (the master stays
  last).

## Evidence (2026-11-12)

- `cmake --build build-tracktion-matched -j8`: app and tests build, no new warnings.
- `ctest` in `build-tracktion-matched`: 13/13 passed. `Chords` covers the assignment (equal chords,
  seventh → triad, held bass, entering top voice, unison, non-overlapping, no self-overlap);
  `ChordLane` (`ChordChecks::voiceTracks`) covers Keep / Delete, names and placement, no instrument,
  parts and per-note values, one undo, refusals, the chord-track entry with and without a track,
  persistence, the registry entry and the dialog checkbox (forced without a track, not stored).
  `CommandChecks` count is 407; the part-menu check accepts the unbound split entry.
- GUI and listening (composer, 2026-11-12): command from the piano roll with Keep, Delete and undo; part
  menu entry; dialog checkbox with and without a MIDI track; voice tracks heard through assigned
  instruments. Reported verified by the user.
