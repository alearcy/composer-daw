# D05 — Audio editing

Status: TODO — last. Depends on D03/D04 and D06–D10, with composer acceptance of MIDI before implementation.

Priority confirmed 2026-10-24: audio-output configuration and instrument hosting support MIDI listening; they do not start audio editing. Reuse the hybrid tracks established in D08.

## Scope

- Import audio and display waveforms.
- Move, split, trim and fade nondestructively.
- Play audio alongside MIDI parts.
- Handle missing media and preserve original files.

## Acceptance

Arrange an audio reference with two MIDI parts, save and reopen with the arrangement intact. Record automated checks, GUI gestures, listening and hardware evidence separately. Implementation and validation have not started.
