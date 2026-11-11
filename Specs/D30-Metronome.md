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

## Implementation

- `UI/ComposerStyleKit` — `Icon::metronome` plus its drawing, covered by the kit's chrome-glyph
  check.
- `Source/ProjectSession` — `metronomeEnabled()`, `setMetronomeEnabled()`,
  `metronomeVolumeDb()`, `setMetronomeVolumeDb()`, `metronomeMinimumDb`, and `applyMetronome()`,
  which writes the view state and the setting-owned level into the open edit and restores a clean
  document's changed status. `newComposition()` and `open()` apply it, so every document starts
  with the click off at the stored level.
- `Source/Commands.h`, `Source/MainCommands.cpp` — the appended command entry, its description and
  its tooltip hint.
- `Source/MainComponent` — the transport glyph beside loop, its click handler, toggle/enable state
  and the settings-dialog wiring.
- `Source/AudioSettingsPanel.h` — the `Metronome click level` slider (−14…0 dB) and its
  `onMetronomeLevel` callback.

## Validation

2026-10-27, Debug build with the paired `.dependencies/tracktion_engine` + JUCE checkout.

Automatic evidence:

- Kit: build + `ctest --test-dir build-style-kit` **1/1** (the new glyph paints inside its 16-pixel
  box without a tile, like every other chrome glyph).
- App: build + `ctest --test-dir build-tracktion-matched` **4/4**, with new checks:
  - `ChromeChecks::checkMetronome` — the toggle starts off, enables and disables the click, leaves a
    clean document clean and the history empty, a new composition starts off, a saved-then-reopened
    document starts off and clean, the level is settable in dB, clamps to the engine's quietest gain
    and to unity, rejects a non-finite value, and a fresh session reads the persisted level back and
    reapplies it to a reopened document.
  - `ChromeChecks::checkChrome` — the metronome glyph's accessible name, its position directly
    after loop in the transport bar, its off state, its accent lamp, its two-way toggle, and that
    `command::metronome` is invokable and discoverable in Commands search.
  - `checkMetronomeAudio` in `TransportTests` — renders the real graph through the engine's hosted
    audio device: silence while the click is off, a click on every beat with the accent on the first
    beat of the bar, a rendered level that scales with the setting (0.6 → 1.0 → 0.2 exactly), and
    the same click level with the master fader pulled to −20 dB, proving the click is mixed after
    the master fader; switching it off silences the output again.

Manual evidence: the app launched from the built bundle and the transport bar renders the new glyph
beside loop at the intended size.

Not claimed: no listening check (the click is unverified by ear), no GUI gesture sweep of the
transport glyph or the settings slider, no VoiceOver check of the new control, and no Windows build.

## Follow-up — 2026-10-27: the click level's travel

The composer reported that the click level's travel could not be told apart from the dialog surface.
The kit's `drawLinearSlider` filled the travel slot with `colours::background`, which is exactly the
window surface, and the Audio settings panel is a window-surface-coloured surface — so the groove
vanished while the cap floated alone. The slot is now a **field-coloured groove with a divider rim**,
wider (6 instead of 4 pixels), which also gives the channel-strip fader and its dot scale a defined
travel. The rule is recorded in [DESIGN.md](../UI/DESIGN.md#colour-and-state).

Automatic evidence: kit build + `ctest --test-dir build-style-kit` 1/1, with a new check that a
horizontal slider over the window background, a horizontal slider over a panel and a vertical slider
over a panel all paint field groove pixels and divider rim pixels, plus a rendered
`slider-travel.png` sheet; app build + `ctest --test-dir build-tracktion-matched` 4/4.

Not claimed: no native gesture on the new slider and no listening check; the rendered result is the
composer's acceptance.

## Follow-up — 2026-10-27: default level and reset gesture

The composer set the click level's default to **-6 dB** and asked for a double-click and an
Option-click on the level to restore it. `ProjectSession::metronomeDefaultDb` is now the single
truth (−6 dB, used when no level has ever been stored), and `AudioSettingsPanel` mirrors it for its
standalone construction while `MainComponent` re-applies it from the session. The slider uses JUCE's
own `setDoubleClickReturnValue(true, default, ModifierKeys::altModifier)`, so both gestures reset the
value and notify the session through `onMetronomeLevel`; the tooltip states the gesture. The
convention is recorded in [DESIGN.md](../UI/DESIGN.md#tools-and-controls).

Automatic evidence: app build + `ctest --test-dir build-tracktion-matched` 4/4. New checks: the
session and the control agree on the −6 dB default and a fresh session reads it, a double-click on
the level resets it, an Option-click resets it, and the reset notifies the session; the rendered-click
check now derives its expected scaling from the same default.

Not claimed: no native Option-click/double-click gesture sweep on the real dialog and no listening
check; the rendered and model behaviour is the composer's acceptance.
