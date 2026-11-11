# DAW for Composers

## Platform

macOS desktop app in the first phase. Windows is a future target.

## Stack

C++ / JUCE, chosen by the user on October 23, 2026 to allow a future Windows version. CMake for builds and checks. No web framework.

The local prototype uses Tracktion Engine 3.5.0 + JUCE 9.0.5, after the technical trial of October 24. The license for any eventual distribution remains to be decided. The user asked to complete the first GUI and stop for testing, then continue one task at a time.

## Brand Commitments

The GUI is dark-first, minimal and quiet, with tactile faders, a muted peacock control accent, oxblood counterpoint and nine measurably separated track colours that musical content inherits. Layout: wide grid, keyboard on the left, velocity and user-addable MIDI controller lanes below, exact values beside the editing surface. Every visual decision belongs to the `UI/` folder: [UI/DESIGN.md](UI/DESIGN.md) is the single design authority and `UI/ComposerStyleKit` is the rendering kit it describes. The final name is still open; "Composer DAW" is the prototype name.

## Users

Composers of film, neo-classical, and orchestral music.

## Product Purpose

Make it easy to write and edit MIDI music, develop chords, and organize the arrangement together with audio. The piano roll is the first confirmed priority.

## Capabilities and Constraints

- First phase: reliable MIDI editing, arrangement and audible instrument playback. Audio editing comes last, after MIDI acceptance and composition work.
- Hybrid tracks must host MIDI and audio clips on the same Tracktion track; no separate MIDI-only/audio-only track model. Planned dedicated FX-return and subgroup/bus tracks are distinct non-clip channel roles (D26). Folders may be visual-only or explicitly converted to summing buses (D27). Every document owns exactly one master channel (D29): it sums the musical channels, hosts audio-effect inserts only (no instrument, no sends, no recording), cannot be deleted and carries a MONO listening fold; buses, FX returns and the master stay pinned at the bottom of the sequencer.
- Load external virtual instruments in VST3, Audio Unit (macOS) and CLAP formats. Configurable audio device, output channels, sample rate and buffer size are required for listening.
- A particularly convenient piano roll for writing and editing parts, including a velocity lane and user-added MIDI controller (CC) lanes.
- Musical arrangement and chord work are part of the goal.
- Principal actions are discoverable through app-local command search (Command-Shift-P on macOS, Control-Shift-P elsewhere) and user-editable, persistent keyboard shortcuts.
- Hardware instruments use the existing VirtualExternal plugin in FX slot 1; the plugin owns MIDI output and audio return. No DAW-specific External Instrument configuration or new direct track MIDI-output selector. Existing project routes remain preserved with explicit, undoable migration. Live monitoring forwards MIDI only; it must not gate the plugin audio return.
- No built-in plugins in the initial phase. A track’s Output currently selects an audio-interface output channel group; D26 adds bus destinations and sends. Its VI occupies the first FX/plugin-chain slot; a left-side channel-strip inspector (D25) adds input trim, serial external-effect slots with bypass and ordering, sends, output, pan, a fader with a post-fader meter, and M/S. The shared track-header column resizes fluidly to reveal controls. D24 adds ordinary physical audio inputs and explicit monitoring, independently of plugin-owned hardware returns. The user confirmed that audio recording/takes are a separate future task.
- The workflow is not aimed at trap, hip-hop, DJ, or lo-fi production.
- Final name, minimum macOS requirements, and distribution policy to be decided.
- No bundled instruments or effects. External plugin hosting is required. MIDI recording from a selected input and independent track monitoring are required; monitoring is automatic during recording. Audio recording, notation and video synchronization remain undefined.

## Product Principles

- Prioritize the composer's work and the editing of parts.
- Let musical time, harmony, and arrangement coexist.
- Verify editing and data integrity before adding complexity.

## Evidence on Hand

The user's brief and choices in this chat, including the MIDI-first, hybrid-track and external-instrument requirements confirmed on 2026-10-24. The approved dark GUI and its tokens are documented in `UI/DESIGN.md` and `UI/ComposerStyleKit`; the ivory D02 prototype and its `UI/PianoRoll.md` note are superseded and removed.
