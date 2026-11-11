# D25 — Full channel-strip track inspector

Status: CLOSED 2026-10-26 — user acceptance after six feedback rounds. Implementation, automated checks and rendered evidence are recorded below; native GUI gestures, listening, latency/PDC and physical-hardware evidence remain open as recorded and are not claimed by the closure.

## Reference and layout

![Logic inspector reference](Assets/D25/logic-inspector-reference.png)

Place the selected track's complete channel strip to the left of the sequencer, separate from the fixed arrangement track-header column and the piano-roll note inspector. Use Logic's channel-strip organization as a functional reference, not its dark theme: retain PRODUCT.md and DESIGN.md's native ivory/green/rust system. Full region-inspector parity and a second output strip are not required by this request.

## Scope

- Show track identity/type, input routing, input gain/trim, instrument and serial FX slots, bus sends and output destination, pan, meters, full fader with numeric level, mute and solo; retain applicable arm/monitor access.
- Input trim is an audio-channel stage before inserts, not hardware preamp gain, MIDI velocity or the output fader. Define exact signal order, ranges, pan law and meter taps before implementation.
- FX 1 retains the current hybrid instrument workflow, including VirtualExternal. Add working external audio-effect inserts after the instrument, with add/remove, editor, bypass and ordering operations. No bundled effects; plugin-format support must not claim deferred CLAP hosting.
- Bus sends expose destination, level and explicit pre/post-fader behavior; output routing remains distinct from sends. Reuse D26's routing model.
- Selection refreshes every control using stable identity; no selection has a clear empty state. Do not accidentally edit every track in a range selection; initially inspect the active track only.
- Keep all sections reachable at minimum window size using suitable scrolling/resizing; preserve sequencer space, fixed headers, editor open/close state, keyboard access and meaningful accessible names. Add an inspector visibility command.

## Acceptance

Select multiple hybrid and bus/FX tracks in turn and edit each channel independently. Verify inserts, trim, pan, fader, sends, output, metering, undo/redo and persistence. Compare native layout against the reference at minimum and normal sizes. Prove actual signal flow separately from UI appearance; include plugin latency/PDC and safe reconfiguration checks where relevant.

## Shared requirements

Use Tracktion state, routing and history, not a parallel UI model. Musical changes support undo/redo and save/reopen; view-only changes do not dirty the project. Preserve older projects and stable track identities. Every new user action uses the shared D17 command registry, appears in Actions/keyboard shortcuts and Commands search, supports a user-assigned keystroke, and exposes live bindings in menus/tooltips. Preserve context-aware availability and native text editing.

## Validation

Record automated tests, native GUI launch/gestures, listening and physical hardware separately. Delegate focused DSP, latency/PDC, sample-accurate or critical real-time validation to the configured DSP specialist only when relevant.

## Implementation (2026-10-26)

### Surface and layout

- `Source/ChannelStrip.h/.cpp` render the selected channel; `MainComponent` hosts it in a `juce::Viewport` placed at the left of the sequencer (`style::metrics::inspectorWidth` = 208 logical pixels, the DESIGN.md value). The arrangement keeps the remaining width, so the fixed 130-pixel header column and the scrolling timeline are untouched by the new column; the piano-roll note inspector stays on the right.
- Sections, in order: identity (channel name with the track-colour stripe, plus record and monitor on the same line for hybrid channels), **Input**, **Trim / Pan** (two knobs), **Inserts** (FX 1 is the instrument slot on a hybrid channel), **Sends**, **Fader** with the stereo meter and its dB scale, Mute/Solo, and **Output** as the last row. See the revision sections below for the 2026-10-26 feedback rounds.
- Every section is laid out from a single block list of up to four columns, so `preferredHeight()` always covers the whole strip and the host scrolls instead of clipping a section. The fader takes a 208-pixel minimum and absorbs any spare panel height, so a taller window lengthens the throw instead of leaving dead space. At 1040×740 the strip scrolls; at 1440×900 the whole strip including Mute/Solo is visible (rendered evidence below).
- Painting uses the kit only: `style::paintChannelBackground` maps the Tracktion role to `ChannelRole::track/fxReturn/bus`, `style::paintLevelMeter` draws the peak/hold/clip states. No new palette, no literal colours.
- The empty state is explicit text ("No channel selected", plus the command hint) with every control hidden. It appears when the project has no channel or nothing is selected.

### Signal order, ranges, pan law and meter taps

- Order per channel: **input** (instrument audio, physical input, or the aux-return sum) → **trim** → **serial external inserts** → **pan/fader** (`VolumeAndPanPlugin`) → **level meter** → sends/output. This is why `Source/InputTrimPlugin.h` exists as a project-local gain stage: Tracktion's `VolumeAndPanPlugin` is a fader-law parameter limited to about +6 dB, and `AudioTrack::getVolumePlugin()` must keep resolving to the real fader.
- `InputTrimPlugin` is a `tracktion::Plugin` created through `EditorBehaviour::createCustomPlugin`, so the type round-trips through save/reopen with the Edit. It is not one of the shipped effects and adds no bundled plugin UI. Range −24…+24 dB in 0.1 dB steps, unity default, 20 ms ramp shared by all channels, unity and settled is a true bypass, and `applyToBuffer` performs no allocation, lock or I/O.
- Trim placement is `inputTrimIndex()`: after the FX return's `AuxReturnPlugin` (its input is the aux-bus sum) and otherwise at the head of the chain. Inserts are placed at the fader's **plugin** index, not its list-state index — the D26 helper mixed the two numbering schemes, which silently appended inserts after the meter; both now use `pluginListIndex` for insertion and `pluginChildIndex` for comparisons/moves.
- Fader range −100…+24 dB with a −18 dB mid-point skew; pan −1…+1 with Tracktion's own pan law; the meter tap is the channel's existing `LevelMeterPlugin` (post-fader, post-inserts). Meters are read through one message-thread `LevelMeasurer::Client` that is re-attached on selection change and released on document replacement, track deletion and destruction. The host owns display ballistics: peak decay, hold tick and clip latch live in the strip; the session reports raw dB.

### Operations and history

- Trim, pan and fader are Tracktion values written through the session. A drag calls `beginChannelGesture`/`endChannelGesture`, which keeps the whole drag inside one undo transaction (Tracktion's idle transaction timer would otherwise split it) and a rejected value still surfaces through `showResult`.
- Inserts: `loadEffect`, `showEffectEditor`, `removeEffect` (D26) plus new `setEffectBypassed` and `moveEffect`. Bypass writes Tracktion's own undoable `enabled` property; ordering moves the plugin state child inside one transaction. Both are reachable from the strip row, from the *Track audio effects* command surface and from `MainComponent::toggleEffectBypass/moveEffect`.
- Sends, output, instrument slot and inputs reuse the D26/D24 code paths through the same menus, so no second model and no duplicate dialogs.
- The strip never edits a range selection: it always renders and writes `selectedTrackIdentity()` (the active channel), which is verified by a regression check.

### Command registry

- New action `command::trackInspector` — "Toggle channel strip inspector", category View, default `⌘⌥Y`, user-assignable, in Actions/Commands search, live binding in menus. Hiding it returns the full width to the sequencer; the choice is view-only and does not dirty the project.
- Arm/MIDI-monitor remain the existing `trackArm`/`monitor` operations; the audio-input monitoring safety dialog deliberately stays with the track-controls surface because enabling it requires the feedback warning.

## Revision 2026-10-26 (user feedback)

1. **Trim and pan are knobs; the fader keeps the long throw.** Trim and pan use `RotaryHorizontalVerticalDrag` in one *Trim / Pan* section with their values beside them, so no second vertical slider competes with the volume fader. The fader keeps 208 pixels of travel at minimum and stretches into spare panel height; the stereo meter now carries a dB scale (+6, 0, −6, −12, −24, −36, −48) with a brighter 0 dB tick.
2. **No focus rings on strip controls.** Every strip control (buttons, toggles, knobs, fader, power glyph) is pointer-only: `setWantsKeyboardFocus(false)` plus `setMouseClickGrabsKeyboardFocus(false)`, so hover and active states carry the feedback. Accessible names and descriptions stay; keyboard users still reach every operation through the shared command registry and Actions search.
3. **Record arm is one state with the track header.** The strip used `recordingOn()` (true only while a take runs) instead of the armed identity, so the strip and the header disagreed. It now reads `armedTrackIdentity()`, lights from the header and lights the header from the strip; the arm/monitor state is part of the strip signature, so both directions converge.
4. **Arm and monitor are the track's own affordances.** `Source/TrackStateButton.h` now owns the record and MIDI-monitor glyphs and the arrangement header consumes it as well, so the strip and the track show the same icons, hit target and on/off language instead of a generic text button.
5. **A send row carries its own level knob and placement control.** Each send is one row: destination (opens the send menu), a level knob (−60…+24 dB, one undo step per drag) and a PRE/POST toggle. Level and placement still go through `setSend`, so pre/post remains chain placement in Tracktion. Because a knob drag would otherwise stop the transport on every tick, `setSend` now stops only when the change is structural (creating a send or crossing the fader) and treats a level or enable change as a live parameter edit; `Tests/AudioRecoveryChecks.h` proves playback keeps running through level and mute edits.
6. **Sends list one under the other**, like the insert effects, instead of hiding their values inside a menu.
7. **Inserts move and can be inserted between existing slots.** `loadEffect(description, identity, beforeSlot)` inserts before an existing slot and the per-slot menu offers *Insert effect before/after this slot*, so a new FX can land between two others; *Move earlier/later* still reorders. Each operation is one undo transaction.
8. **A modest power glyph replaces the wordy bypass button.** The insert row ends in a small `PowerButton` drawing the power symbol (arc plus bar) in accent when active and muted when bypassed; the insert name dims while bypassed. The same actions remain in the insert menu.

### Revision evidence

`Tests/ChannelStripChecks.h` additionally covers: trim and pan being rotary while the fader stays linear with ≥200 pixels of travel; no strip child taking keyboard focus; strip record and monitor being `TrackStateButton`s; strip arm and header arm agreeing in both directions; the send level knob and PRE/POST toggle writing the aux send; sends listed as rows; and `loadEffect(..., 0)` inserting between two existing inserts with a single-step undo. `Tests/AudioRecoveryChecks.h` (Transport suite, real software audio device) covers send level and mute edits keeping playback running while a pre/post move stays a structural change. Full suite 4/4 after the revision, and the four `d25-inspector-*.png` renders were regenerated. Native gestures, listening and latency/PDC remain open as recorded above.

## Revision 2 2026-10-26 (user feedback)

1. **The output destination closes the strip.** It moved below Mute/Solo, so the strip reads input → channel → fader → state → output.
2. **The role caption is gone.** "Hybrid track" was noise; the role still shows through the `FX`/`BUS` header badges and the strip's own section set.
3. **Record and monitor share the channel-name line**, right-aligned and without the descriptive caption. A long name truncates with an ellipsis (`Label::setMinimumHorizontalScale(1.0f)`) instead of shrinking the type, and the full name stays in the label tooltip.
4. **No separate Plugin slot.** FX 1 *is* the instrument slot and reads "FX 1: Choose instrument…" when empty, so the obvious rule ("the first insert may be a virtual instrument") is the only rule shown.
5. **Sends are visible slots.** The section lists one row per FX return instead of hiding them behind a menu, each with its own level knob and PRE/POST control; a return without a send shows a one-click "Send to FX n" slot.
6. **The bypass glyph is drawn correctly.** JUCE measures a centred arc from 12 o'clock, so the previous gap sat at nine o'clock and the bar looked clipped. The gap is now at the top and the bar runs from above the ring through it to the centre, like ⏻.
7. **Choosing the effect sets up the whole send.** `MainComponent::createSendWithEffect` creates the FX return, loads the chosen effect on it, creates the send at 0 dB post-fader and returns the selection to the source channel; the Sends section offers it as "New FX send…". `loadEffect` failure rolls the return back instead of leaving an empty channel.
8. **Send rows match the insert rows.** Both are 26 pixels high and the send knob is a 30×26 rotary, so the strip's fader stays the only large control.
9. **Loaded slots use the active colour.** An enabled insert or send draws on the content colour (peacock) with a readable foreground; a bypassed insert or muted send falls back to the field colour with muted text.

### Revision 2 evidence

`Tests/ChannelStripChecks.h` additionally covers: the section order ending in Output, the absence of a Plugin section, FX 1 as the instrument slot, the name line sharing its row with record/monitor and truncating rather than shrinking, a one-click "Send to FX 1" slot that creates the send, `createSendWithEffect` producing return + insert + send with the source still selected, and the new send appearing with its own knob. Full suite 4/4 and the four `d25-inspector-*.png` renders were regenerated.

## Revision 3 2026-10-26 (user feedback)

1. **Section titles are plain captions.** The disabled rule under each heading is gone; the letterspaced word alone separates the sections.
2. **The fader has no title.** It is the only long-throw control in the strip and reads by position and its dB scale, so the "FADER" caption was removed.
3. **Send row order is placement, slot, readout, knob.** PRE/POST comes first so the same column lines up down the section, then the FX-return slot, then the numeric level and finally the level knob.
4. **Every send knob has a dB readout.** A right-aligned label next to the knob shows the level (−inf…+24 dB) and follows the knob while it is dragged.
5. **Pan and width are two knobs.** Pan stays Tracktion's channel pan (L/R balance); width is a new mid/side stage: `Source/StereoWidthPlugin.h`, a project-local `tracktion::Plugin` created through `EditorBehaviour::createCustomPlugin` like the trim. `trackWidth`/`setTrackWidth` (`0` = mono, `1` = unchanged, `2` = double side, default `1`) lazily create the stage after the trim and before the inserts, so inserts still see a true stereo pair and the meter stays post-fader. The stage ramps width over 20 ms, shares one value per sample so the channels stay phase-coherent, and does no allocation, lock or I/O on the audio thread; the value is undoable and persists with the track.
6. **Pan and width sit immediately before the fader**, so the strip reads input → trim → inserts → sends → stereo image → fader → mute/solo → output.
7. **The lone trim is centred.** Its knob is horizontally centred on the strip with the value underneath; the width-only spacers are invisible so they never appear as unnamed controls.

### Revision 3 evidence

`Tests/ChannelStripChecks.h` additionally covers: no `Plugin` or `Fader` heading and an `Output` section last; `Pan / Width` after `Sends`; the trim knob centred on the strip; the width knob creating the stage, range validation and single-step undo; a send row reading placement → slot → dB readout → knob with the readout following the knob; and a signal test on the real mid/side stage (`initialise` + `applyToBuffer` at 48 kHz): width 0 silences a fully side-signal pair, width 1 passes it unchanged, width 2 doubles it, and a centred signal is untouched at width 2. Full suite 4/4 and the four `d25-inspector-*.png` renders were regenerated.

## Revision 4 2026-10-26 (user feedback)

1. **An insert slot opens its editor on a left click.** `ChannelStrip::SlotButton` keeps the normal button action for the editor and adds a right-button path to the option menu, so bypass, ordering, insertion and removal stay reachable without crowding the everyday click. The instrument slot follows the same rule: left click opens its editor when loaded, and asks for an instrument when the slot is empty; right click always opens the slot menu. `MainComponent::openEffectEditor` performs the open, and `showEffectEditor` still reports a missing or editor-less plugin through the status line.
2. **The send dB readout follows the knob.** Rows now read placement → slot → level knob → dB readout, so the number sits immediately next to the control that changes it.
3. **Stereo width is a 0–100 % control with a widening face.** The session range is now 0…1 (`0 %` = mono, `100 %` = untouched stereo) and the strip's `WidthKnob` paints its own face: two arcs that open like a fan as the image widens, a rim pointer on the same rotary scale as the other knobs, and a hover accent on the ring. The control remains the mid/side stage described in revision 3, so the graphic and the audio share one value.
4. **Mute is red and solo is yellow, everywhere.** The kit gained one palette token, `colours::solo` (`#D8B23C`, `tokens.json` and the Impeccable sidecar bumped to 1.4.0); mute keeps the existing oxblood. Both the arrangement header and the channel strip now use one shared `MuteSoloButton` from `Source/TrackStateButton.h`, which paints the label with `foregroundOn(on-colour)` so the yellow lamp carries dark text and the red one light text. Root and kit `DESIGN.md` record the lamp rule.

### Revision 4 evidence

`Tests/ChannelStripChecks.h` additionally covers: an insert slot opening its editor on the primary action and its menu on a real right-click `MouseEvent`; the send row order including the readout after the knob; the width knob reading 0–100 %, the 0…1 range refusing out-of-range values, and a pixel check proving the knob redraws its inner fan between 0 % and 100 %; plus the mid/side signal test at 0 %, 50 % and 100 %. Full suite 4/4 and the four `d25-inspector-*.png` renders were regenerated with solo on the bus and mute on the hybrid channel so both lamps appear.

## Revision 5 2026-10-26 (user feedback)

1. **A send can be bypassed like an insert.** Each send row now ends with the same `PowerButton` glyph after the dB readout, so the row reads placement → slot → level knob → dB readout → power. The glyph toggles the send's own `enabled` flag through `setSend`, which is Tracktion state: a bypassed send keeps its level and placement, the slot label dims, and the glyph mutes to the secondary colour. Row columns were tightened (32/28/40/26) so the five-column row still leaves a readable destination label.
2. **A control never rebuilds the strip inside its own click handler.** Adding a fifth control per send exposed a latent hazard: every strip callback notified the host, whose `refresh()` rebuilt the strip and destroyed the very button whose `onClick` was still on the stack. `ChannelStrip` now derives from `juce::AsyncUpdater`: while a control callback runs (`inControlCallback`), `refresh()` only marks the view dirty and the rebuild happens on the next message, so the component is never freed from inside its own callback. Host-initiated refreshes still rebuild synchronously, which is what tests and menus rely on.

### Revision 5 evidence

`Tests/ChannelStripChecks.h` covers the five-column send row order, that a new send starts powered on, that the glyph bypasses the send (Tracktion state false), that the rebuilt row shows the dimmed glyph, and that powering it back on restores the send.

Chasing intermittent crashes in this round found a second, test-only hazard: row controls are recreated on every rebuild, so the check held a pointer to a send knob across two refreshes and then wrote through it. The check now looks row controls up after the last refresh (`sendRow()` helper). With both hazards removed the suite ran twelve consecutive times without a failure and three consecutive `ctest` runs passed 4/4; the four `d25-inspector-*.png` renders were regenerated.

## Revision 6 2026-10-26 (user feedback)

1. **The virtual instrument carries the same power glyph.** FX 1 is an insert like any other, so its row now reads slot → power. `instrumentBypassed`/`setInstrumentBypassed` write Tracktion's own plugin `enabled` state (undoable, persisted), so a bypassed instrument keeps its plugin and its editor while producing no sound. The glyph is disabled and muted while the slot is empty, the slot label dims when bypassed, and the instrument bypass joins the strip signature so both directions converge.

### Revision 6 evidence

`Tests/ChannelStripChecks.h` covers: bypassing a channel without an instrument and an empty FX 1 slot both failing; loading the hosted instrument fixture; bypass keeping the instrument loaded; undo restoring it; the strip showing a disabled glyph on the empty slot; and — with the instrument loaded — the glyph sitting after the slot, bypassing and restoring the instrument through `MainComponent::toggleInstrumentBypass` with the dimmed state after the rebuild. Full suite 4/4 (four consecutive runs) and the four `d25-inspector-*.png` renders were regenerated.

## Evidence (2026-10-26)

### Automated

Debug macOS arm64, local Tracktion 3.5.0 / its JUCE 9.0.5 submodule:

```sh
cmake --build build-tracktion-matched --parallel 8
ctest --test-dir build-tracktion-matched --output-on-failure
```

`Tests/ChannelStripChecks.h` (run inside the ProjectSession suite) covers: unity trim with no extra stage; −24…+24 rejection; stage creation with read-back, undo and redo; one undo step for a whole trim drag; the real chain order trim → insert 1 → insert 2 → fader; insert bypass with undo; ordering with undo/redo and rejection at the chain ends and for stale slots; a finite channel-meter reading and no reading without a channel; save/reopen of trim, inserts and roles with a clean document; the strip's hybrid and bus section sets, control count and accessible names; the strip living in its own scrolling column with the arrangement to its right; fader/pan/trim/mute/solo writing the Tracktion channel; bypass and ordering through `MainComponent`; a range selection inspecting and editing only the active channel; the inspector command in the registry, in search, with a live default and a user-assigned binding that hides and re-shows the strip; and the empty state after deleting every channel.

Full suite: 4/4 passed (MidiEditing, ProjectSession, Transport, TracktionFeasibility), including the pre-existing D17/D19/D21/D26/D27 command, control, routing and folder checks. Two pre-existing expectations changed with the new column: the registered-action count (75 → 76) and the track-column clamp, which now keeps the documented minimum header width (160 px) of musical canvas instead of the old 180 px constant.

Rendered evidence (`--render-commands <dir>`): `d25-inspector-1040x740.png`, `d25-inspector-1440x900.png` (bus channel) and `d25-inspector-hybrid-1040.png`, `d25-inspector-hybrid-1440.png` (hybrid channel) show the native layout at minimum and normal sizes.

These checks prove model wiring, view wiring and rendering. They do not prove audible gain, send/return balance, pre/post-fader loudness, meter calibration, plugin latency compensation or realtime behaviour.

### Native GUI

Not performed in this session: the app bundle builds, but the rebuilt app was not launched or driven by the agent (project preference: the user performs GUI and listening acceptance). Layout is therefore proven by component snapshots, not by native gestures.

### Listening, latency/PDC and hardware

Not performed. No interface, external effect or instrument was used, so audible trim/fader/send behaviour, insert latency compensation and safe reconfiguration under a real device remain unverified.

### DSP specialist

The configured DSP specialist was not delegated: this session exposes no subagent/delegation tool, and no substitute model was used. Sample-accurate verification of the trim ramp, insert PDC and meter calibration therefore stays open.

## Manual acceptance

1. Select a hybrid track: confirm the strip shows Input (MIDI/audio), Trim, Plugin, Inserts, Sends, Output, Pan, Fader with meter, Mute and Solo, and that the arrangement starts to its right at both minimum and normal window size.
2. Load an instrument and two external effects; confirm `FX 1` is the instrument, the effects follow it, bypass the instrument with its power glyph and confirm it goes silent while keeping its editor, bypass one insert and confirm the audio changes, then move it earlier/later and confirm the order and the undo steps.
3. Drag the trim, pan and width knobs and the fader; confirm each drag is a single undo step, width at 0% collapses to mono and 200% widens, the meter follows the fader, the dB scale is readable, and double-click returns each to its default.
4. Confirm no strip control shows a focus ring, that arm/monitor in the strip and in the track header are the same icons and the same state in both directions, and that a left click on an insert opens its editor while a right click opens the slot menu.
5. Toggle mute and solo on a channel and confirm the header and strip lamps agree: red for mute, yellow with dark text for solo.
6. On a send row, turn the level knob and flip PRE/POST; confirm the level and the pre/post behaviour change and undo in one step. Bypass the send with its power glyph and confirm only the wet path disappears. Insert a third effect *between* two existing inserts from the slot menu and confirm the order.
7. Use *New FX send…*, choose an effect, and confirm the FX return, its insert and the send slot with its knob appear in one step.
8. Select a bus and an FX return in turn and confirm the strip switches to their sections (no instrument slot), that sends appear only where they are accepted, and that a range selection still inspects only the active channel.
9. Hide the inspector with the command and a user-assigned shortcut, confirm the sequencer takes the width back, then show it again; save, reopen and confirm trim, inserts, bypass states, pan, fader, sends and output are restored.
10. Delete every channel and confirm the strip shows the empty state rather than stale controls.

## User acceptance

2026-10-26: after six rounds of feedback on the strip (knob trim/pan, long fader with dB scale, shared record/monitor and mute/solo lamps, visible send slots with knobs, pre/post and power, editor-on-click slots, 0–100 % width with its own graphic, instrument bypass), the user asked to close the task. This records manual acceptance of the behaviour and layout they used; the automated, native-gesture, listening, latency/PDC and realtime evidence categories stay as separately recorded above.
