# D30 — Metronome

## Status

DONE 2026-10-27. Requested by the composer: a metronome whose click volume is adjustable from the
settings, with its icon beside the loop icon in the transport bar.

## Scope

1. A click that follows the transport tempo, with an accent on the first beat of each bar.
2. A metronome glyph in the transport bar, directly beside the loop glyph, lit in the accent while
   the click is running.
3. One click level, adjustable from the settings, kept as an application setting.
4. The toggle is a registry action with a default binding, a live tooltip, an entry in the
   Actions/keyboard-shortcuts list and in Commands search.

Out of scope: count-in, click patterns per time signature, separate click output routing, MIDI
click notes, tap tempo.

## Design decisions

- **Tracktion owns the click.** `Edit::clickTrackEnabled`, `Edit::setClickTrackVolume` and
  `Edit::clickTrackEmphasiseBars` drive the engine's own `ClickNode`, which is summed into the
  output device after the master graph. No custom DSP, no second clock and no click track in the
  document's track list. The composer's mix therefore never moves the click: it is post master
  fader, post master fold and outside every bus and send, and it can never be recorded into a part
  or exported with MIDI.
- **On/off is transport state, not document state.** A new or reopened composition always starts
  with the metronome off, exactly like the loop (UI07). Toggling it never dirties a clean document
  and never creates an undo step; a dirty document keeps its dirty state.
- **The level is an application setting.** `Engine::PropertyStorage`'s
  `SettingID::lastClickTrackLevel` stores it, `ProjectSession` seeds its copy from there when it
  starts, and every new or reopened document receives that level. Tracktion clamps the click gain
  to 0.2…1.0, i.e. **−14 dB…0 dB**, so the setting is exposed in dB over exactly that range and the
  readout never lies about the quietest click the engine can render. Silence is the toggle, not
  0 dB.
- **Bar emphasis is always on.** A metronome without a downbeat accent is not useful for bar-count
  composition work, so it is not a user setting.
- **Binding.** `command::metronome` is appended to the enum (persisted IDs are never renumbered),
  category Transport, default `K`, enabled like the loop. The glyph is
  `style::Icon::metronome`, a tapered case with pendulum and weight, added to the kit's icon set so
  no surface paints a literal path of its own.
- **Where the level lives in the UI.** The click level is an audio setting, so it is a row in the
  Audio settings dialog (`AudioSettingsPanel`, opened from the settings glyph and `⌘,`) beside the
  device setup, not a new dialog and not a second menu.

## Invariants

- One command registry: the transport glyph, the command search, the Actions list and the tooltip
  all resolve to `command::metronome`; nothing else calls the session directly.
- The click never becomes musical model state: no track, no clip, no note, no undo entry.
- The level setting and the toggle are the only inputs; no hidden state, no parallel persistence.
- The glyph is a borderless 16-pixel vector in a 28-pixel target, like every other transport glyph;
  lit state is a colour, never a tile, fill, border or underline.

## Later decisions

Decisions taken during feedback. Where they differ from the text above, they win.

- The click level defaults to −6 dB; double-click or Option-click restores it.

## Evidence

[History and evidence](../Evidence/D30-Metronome.md).
