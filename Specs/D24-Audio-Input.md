# D24 — Audio input

Status: DONE 2026-10-25 — user acceptance: "chiudi D24". D24 covered audio input selection and explicit monitoring only; audio recording/takes stay in D05. Depends on D07/D08/D17/D19.

## Confirmed scope

The user confirmed that audio recording/takes belong to a separate future task. D24 implements only ordinary DAW audio input selection and explicit monitoring. D05 is not an implicit recording specification.

- Configure enabled interface input channels globally; choose None, mono or a stereo pair per hybrid track, independently of MIDI input and audio output.
- Explicit, default-off audio monitoring. No automatic arming or audio recording. Changing the selected source resets audio monitoring off in the same undo transaction.
- VirtualExternal retains ownership of its MIDI/audio return; no plugin port/channel settings are read or changed. Enabling DAW monitoring warns against selecting that same return or duplicating interface direct monitoring, and against feedback. (Changed 2026-11-15, D106 acceptance: at the composer's request the confirmation dialog is gone; the warning lives in the monitoring command's description.)
- Tracktion owns musical state/history and native input destinations. New actions use the shared command registry, searchable Actions/Commands and assignable keystrokes. Older schema-1/2 projects remain readable.

## Implementation

- **Audio settings** now exposes individual physical input-channel checkboxes as well as outputs, rate and buffer size. Inputs are not opened by default. macOS bundle has `NSMicrophoneUsageDescription`; choosing/configuring track inputs requests AVFoundation permission and explains denial/recovery via System Settings.
- Each track overflow provides **Choose Audio Input**, **Audio Input Monitoring: On/Off**, and **Configure Audio Input Groups**. These are three new unassigned-by-default shared actions. The existing speaker action is explicitly MIDI monitoring; it does not gate a plugin return.
- Input grouping splits one group into mono channels or combines consecutive channels into stereo using Tracktion device configuration. It is a computer setting, not musical history. Enable both physical channels before selecting a stereo pair. Existing saved routes invalidated by a group change stay visible/unconnected.
- Overflow shows **A** when physical audio monitoring is requested, **A!** when its saved source is unavailable, and **...** when off. Accessible titles/tooltips identify the source, monitoring state and output. Routing menu hints use current command bindings.
- `composerAudioInput`, `composerAudioInputName` and `composerAudioMonitor` live in each Tracktion track state. Native destinations are reconciled on the message thread and are never audio-record-armed. Runtime reconciliation preserves clean saved state/history; route and monitor changes use Tracktion undo/redo.
- Saved input keys bind the audio backend, configured input-device name, native input-group ID, physical channel indices and names. There is no default-input fallback. Missing devices/channels retain their saved display label. JUCE exposes configured device names here, not a portable hardware-serial identity; distinct devices with indistinguishable names/layouts cannot be distinguished by this API.
- Tracktion wave-input IDs alone hash channel labels. A small checked-anchor addition in the existing build-local Tracktion generator verifies the saved key and explicit monitor flag when constructing physical live-input graph nodes. This prevents a different same-label device from reconnecting before UI reconciliation. No dependency checkout or audio-callback processing is modified. Native Tracktion nodes perform channel copying, mixing and output routing.

## Acceptance and evidence

### Automated

Debug macOS arm64, local Tracktion 3.5.0 / its JUCE 9.0.5 submodule:

```sh
cmake -S . -B build-tracktion-matched -DCMAKE_BUILD_TYPE=Debug
cmake --build build-tracktion-matched --parallel 4
ctest --test-dir build-tracktion-matched --output-on-failure
```

Final full CTest: 4/4 passed in 8.88 s — MidiEditing, ProjectSession, Transport, TracktionFeasibility. App and tests build. Bundle microphone-usage text verified with PlistBuddy.

`Tests/AudioInputChecks.h` drives the real Tracktion hosted software device with four inputs/four outputs:

- Mixed mono and stereo groups on different tracks, separate output pairs.
- All routes silent with monitoring off; mono channel isolation and stereo left/right isolation while stopped and playing. Unwanted output channels below `1e-6`; stereo levels within `1e-5` of the supplied samples.
- Invalid input/group rejection; default-off input selection; independent MIDI monitor state; native physical targets never record-armed.
- Undo/redo of monitoring and None, save/reopen with exact routes, graph-construction rejection of a same-label route with mismatched saved identity before reconciliation, visible missing source and closed-device behavior.
- 48 kHz/128 samples to 96 kHz/256 samples, preserved isolation, clean device-only configuration/history, disconnection after stereo-group splitting.

`Tests/CommandChecks.h` covers all 61 registered actions, new-action discovery/default availability, user-assigned audio-monitor binding, and immediate disable through the shared command. Existing project/MIDI/plugin/track-state regression suites also pass. These fixtures do not prove a physical device swap, native permission denial, or live VirtualExternal hardware coexistence.

The isolation fixture exposed delayed graph rebuilding after input target changes. Reconciliation now explicitly requests and dispatches a rebuild only when destinations change; the no-message-loop signal checks cover this regression.

### Native GUI

Rebuilt Debug app launched with `open -n`; its process was verified. Input selection, permission prompt/denial, enable/cancel confirmation, menus at compact/large track heights, keyboard-only gestures and VoiceOver are not manually verified.

### Listening and physical hardware

Not performed. No microphone/interface signal was connected or auditioned. No physical latency/jitter, feedback-safety, or sustained real-time deadline claim is made.

### DSP specialist

The configured `deepseek/deepseek-v4-flash-0731` / high-reasoning specialist could not be delegated: this session exposes no subagent/delegation tool. No substitute model was used. Focused deterministic channel/routing checks ran inline; specialist validation remains open. Release, sanitizer and callback-allocation/deadline measurements were not run.

## Manual completion procedure

1. Open **Audio settings**, select the intended interface and enable needed input/output channels. Check macOS Microphone permission. Do not route speakers back into a live microphone.
2. Open track **... → Configure Audio Input Groups** if mono/stereo grouping needs adjustment; choose a mono source on one track and a stereo pair on another via **Choose Track Audio Input**. Choose separate audio output pairs. Confirm silence before enabling monitoring.
3. Use headphones/isolated sources. Enable **Audio Input Monitoring** on one track, accept the warning, then the other. Verify channel/output isolation, On/Off, None, Cancel and undo/redo. Do not enable the DAW route for the return already supplied by VirtualExternal or interface direct monitoring.
4. Save/reopen; disable/re-enable channels, change device and unplug/reconnect it. Confirm unavailable sources remain named/unconnected rather than substituting another input. Test permission denial/recovery separately.
5. Confirm MIDI recording and MIDI monitoring still work independently, VirtualExternal remains plugin-owned, and no audio take is created. Check command search, shortcut reassignment and native text editing.

## Regression follow-up — sparse inputs and playhead stalls

User reported enabled interface inputs absent from the track list and a jerky playhead after D24.

### Diagnosis

- The saved EVO16 configuration enabled physical inputs **2 and 10** independently (`audioDeviceInChans=1000000010`). Tracktion still described stereo pairs. The original key validation required every channel in a group to be active, so it hid both partial pairs; the original group menu then had nothing to split.
- An OS `sample` of the running app (three seconds, `/tmp/d24-stutter-sample.txt`) showed the main UI timer blocked in `updateMidiInputs → updateAudioInputs → audioInputKey → CoreAudioIODevice::getInputChannelNames → AudioObjectGetPropertyData`. Discovery was repeated per group, with further repeats for route reconciliation/labels. CoreAudio channel names involve synchronous driver IPC; the software hosted fixture had hidden that cost.
- The primary track **In** selector also offered MIDI only, making ordinary audio input access unnecessarily dependent on overflow.

### Fix and regression proof

- Partially enabled stereo groups are split into native mono groups without enabling neighbouring physical channels or monitoring. Fully enabled stereo pairs retain their grouping. Source identities, unavailable-route safety and existing isolation checks remain intact.
- Device/channel metadata is captured once per configuration revision. Cached discovery is invalidated by both JUCE/Tracktion device notifications; cheap device identity, active-mask and native group fingerprints also catch changes before asynchronous notifications arrive. Track labels and steady route reconciliation reuse that discovery cache. It is not a second musical routing authority. Graph construction still independently validates current hardware identity.
- The primary **In** menu now has separate MIDI and audio sections, with direct audio source choices, audio None and a live-bound action for permission/input selection. Input tooltips identify both sources; MIDI and audio monitoring remain independent.
- New `Tests/AudioInputDeviceChecks.h` supplies a 24-channel driver fixture with only inputs 2 and 10 active. It proves both appear as mono, disabled neighbours remain closed, selection never auto-monitors, explicit monitoring works, disable/re-enable invalidates discovery, and device notifications refresh metadata. It counts driver channel-name calls: **zero over 100 steady transport/UI reconciliation cycles** after warmup, including source-label/list reads. Saved project cleanliness is checked across device-only enablement changes.
- Final full Debug app/test build succeeded; CTest **4/4 passed in 8.00 s**. No new DSP or audio-thread processing was introduced.

### Evidence boundaries

The baseline stall was sampled in the user’s running native process. The patched build and deterministic regression checks are separate evidence. The existing app session was **not forcibly closed/relaunched**, to preserve any unsaved work. The user subsequently confirmed both regressions resolved; that is separate native manual acceptance, not a physical signal/latency measurement. No new listening, permission-denial or physical signal/latency test was performed. D24 remains IN PROGRESS pending that acceptance.

## Settings follow-up — visual channel selection and Select All

The user requested clearer visual input/output selection and Select All.

- Retain JUCE’s individual input/output checkboxes, device selection, Test, sample rate and buffer controls. Wrap the native selector in a larger **660 × 600**, resizable window with a viewport, minimum **560 × 460**, so controls are not clipped. Guidance explains that each channel list scrolls separately.
- Add visible **Select All Inputs** / **Select All Outputs** buttons and two shared, unassigned-by-default remappable commands. Current bindings appear in tooltips; the settings panel dispatches these two shortcuts while preserving native text editing and not enabling background transport shortcuts.
- Each action enables exactly the selected interface’s channel range on one side, preserving the other mask, track source/output assignments, MIDI settings, monitor flags and musical history. No audio recording or automatic monitoring. Missing devices and input-permission denial show recovery guidance; errors and success feedback are visible inside settings. No input device is guessed when none is selected.
- Expanded sparse-driver checks cover independent Select All masks, no project dirtiness/history change, actual native input/output checkbox callbacks, visible button callbacks, live tooltip hints and minimum/default panel bounds. A rendered software-device settings panel was visually inspected; its artifact is `Composer-D24-Audio-Settings.png` under the TransportTests temporary directory. This is an offscreen native-component check, not physical-device gestures/listening.
- Both earlier input/playhead regressions were accepted by the user. The new settings interaction and hardware-signal acceptance remain pending. Final full Debug build succeeded; CTest **4/4 passed in 8.08 s**. The command registry now contains 63 actions.

Stop after D24; no D25/D26/D27 work started.

## Settings follow-up — visible channel checkboxes

The user reported that the input/output channel lists showed near-invisible checkboxes.

- Cause: `LookAndFeel_V4` derives `ToggleButton::tickColourId` from the dark scheme's default text colour (effectively white), while the D24 settings list rows are light (`0xfffaf8f2`). Checked rows therefore drew a white tick and an almost-white 50% outline on a near-white background.
- The composer light-theme colours are now one shared authority, `Source/ComposerTheme.h` (`palette` plus `applyComposerLookAndFeel`), used by `MainComponent` and by the rendered regression check. It sets `tickColourId` to the palette green, `tickDisabledColourId` to a mid grey, and restates `ToggleButton::textColourId`.
- `Tests/AudioInputDeviceChecks.h` now applies that shared look and adds a pixel check: a checked channel toggle rendered to an image must contain a pixel matching the tick colour, so a regression to an invisible tick fails automatically.
- Final Debug build succeeded; CTest **4/4 passed in 8.03 s**. The rendered artifact `Composer-D24-Audio-Settings.png` (TransportTests temporary directory) was visually inspected: every checked channel shows a green tick with a visible grey box outline. This is an offscreen native-component render, not a physical-device gesture or listening check. The already-running app session was not relaunched, so the user must reopen Audio settings in a fresh build to see it.

## Closure — 2026-10-25

User acceptance: “chiudi D24”. D24 is closed: global interface input-channel enablement, per-track mono/stereo input selection, explicit default-off audio monitoring, Input Groups, permission guidance, cached device/channel discovery, the sparse-input and playhead-stall regressions (accepted earlier by the user), and the settings follow-ups (visible channel checkboxes, Select All, shared composer look-and-feel).

Evidence stands as recorded above: Debug arm64 build plus CTest 4/4, `Tests/AudioInputChecks.h`, `Tests/AudioInputDeviceChecks.h` (zero driver channel-name calls across 100 steady cycles) and `Tests/CommandChecks.h` (63 actions), plus offscreen rendered checks of the settings panel and channel ticks. Native permission denial/recovery, physical device swap, live VirtualExternal coexistence, VoiceOver and any listening/latency/hardware measurement inside the running app were not separately exercised; specialist DSP validation, Release/sanitizer runs and callback-allocation measurements remain unperformed. Scope stayed audio input and monitoring — no audio recording, no DSP change, no D25/D26/D27 work started.
