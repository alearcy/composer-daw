# D93 — Track creation: Tracks menu, Add Multiple Tracks, one-step sends and buses

Status: CLOSED 2026-11-02 — user acceptance: "funziona tutto". Extends [D13](D13-Quick-Track-Creation.md) (quick creation), [D26](D26-FX-And-Bus-Tracks.md)
(FX/bus roles, sends, outputs) and [D56](D56-Mixer-Bank.md) (mixer bank and dock).

## Problem

D26 creation commands exist but are orphaned: no menu-bar entry, the D13 `+` is gone, the mixer has no
creation gesture, and the Sends menu needs two trips (create the return, then reopen to send into it).

## Scope

- **Native `Tracks` menu** (between Edit and View): `New Audio/MIDI Track`, `New FX Track`, `New Bus Track`,
  `Add Multiple Tracks…`, then `Route Selected to New Bus` and `Send Selected to New FX Track`. Every item is a
  D17 registry command with an assignable keystroke and a live binding in the menu. "Hybrid" never appears in
  the UI; the role stays `hybrid` in the model.
- **English only.** Default names become `Track N`, `FX N`, `Bus N`; touched undo/error strings in English.
- **Double-click** on empty sequencer track-column space (D13, unchanged) and on empty space in the mixer
  bank's musical area creates one Audio/MIDI track. The FX/bus dock does nothing on double-click. No `+`.
- **Placement:** Audio/MIDI tracks go to the end of the musical tracks; FX, bus and master stay pinned at the
  bottom.
- **Add Multiple Tracks dialog:** type (Audio/MIDI, FX, Bus), count (1–64), base name (numbered `Name 1…n`,
  default per type), colour (shared colour picker; none = default), output (Master, an existing bus, or New bus
  that gathers them), "Put in a new folder", and — Audio/MIDI only — an instrument (none or a VST3/AU instrument,
  one instance per track). One undo step creates everything except instrument loads, which use the existing
  asynchronous loader per track.
- **Sends can target buses (interview answer 1b).** Every bus owns an Aux Return, created with the bus; older
  buses gain one silently on open. Send menus list FX and bus destinations, excluding self and any destination
  that would close a feedback loop. The feedback check follows outputs and sends together for both `setSend`
  and `setTrackOutput`.
- **One-step creation from the Sends menu:** `New FX Track` and `New Bus Track` create the destination and the
  send (post-fader, 0 dB) in one undo step, and keep the source selected.
- **From selection:** `Route Selected to New Bus` creates a bus named from the selection's common name prefix
  (fallback `Bus N`, no inherited colour) and routes each selected compatible track's output to it.
  `Send Selected to New FX Track` creates one FX track and a post-fader 0 dB send from each selected track that
  accepts sends. Both are one undo step.
- **Top bar:** remove the settings gear. Audio settings and keybindings stay in the macOS app menu, Commands
  search, and the File menu on non-macOS builds.

## Non-goals

`+` buttons; mixer dock double-click; Output-menu "new bus"; template saving; per-track instrument choice in the
dialog.

## Acceptance

Tracks menu shows the six items with live keys; each creates the right role with English names, at the right
place, undoable in one step. Mixer and sequencer empty double-clicks create one Audio/MIDI track. The dialog
creates N tracks with colour, output, folder and (Audio/MIDI) instrument. A send to a new FX or bus track is
created in one step. Sends to buses work, feedback loops through any mix of outputs and sends are rejected, and
bus/FX deletion lists incoming sends. Save/reopen keeps everything. The gear is gone.

## Implementation (2026-11-02)

- `ProjectSession::addTracks(NewTracks)` is the one creation path; `addTrack/addFxTrack/addBusTrack` call it. One
  transaction covers channels, the new bus, routes and the folder. `insertRoutingChannel` gives FX **and bus**
  channels an Aux Return; `ensureBusReturns` adds one to older buses at open (import-time, no undo, not dirty).
  Folder-to-bus conversion uses the same path; its conflict check ignores the return and reports incoming sends.
- `routingWouldCycle` walks outputs and aux sends together; `setSend` (on creation) and `setTrackOutput` use it.
  `sendDestinations(source)` filters self and loop-closing targets for the Sends menu and the D25 inspector.
- `sendToNewChannel(sources, fx|bus)` and `routeToNewBus(sources)` are one undo step each. The bus name is the
  sources' common prefix with trailing digits trimmed, plus " Bus".
- `loadInstrument(description, tracks)` queues one instance per track through the existing async loader.
- Native `Tracks` menu (index 2); commands renamed to English labels; three new registry IDs appended, no
  default keys. Mixer `mouseDoubleClick` on empty bank space; the settings glyph and its popup are removed.
- Default names `Track N` (also MIDI import); bus cables in the mixer take the bus colour.

## Validation

- **Automated:** `rtk proxy ctest --test-dir build-tracktion-matched --output-on-failure` — 5/5 passed.
  `Tests/TrackCreationChecks.h` covers names, multi-create with colour/new bus/folder and one undo, count
  validation, FX numbering, one-step send to a new bus/FX (post-fader 0 dB, source stays selected, one undo),
  route-to-new-bus naming and undo, bus aux returns, send/output loop rejection, destination filtering, bus
  deletion listing an incoming send, save/reopen of a bus send, and an older bus gaining its return on open.
  `MixerChecks` covers the empty-bank double-click (and undo) and no creation from strips or the dock;
  `ChromeAndToolsChecks` the five-menu bar, Tracks rows with live keys and no "hybrid", and no settings glyph;
  `CommandChecks` 219 registered actions. Existing checks updated for English names and aux numbering.
- **Native GUI:** the Debug app was launched with `open -n` and its process verified. Menus, dialog, colour
  picker, Sends menu and double-clicks were not driven by hand.
- **Listening / hardware:** not performed; summing of sends into buses is unverified by ear.

## Follow-up 2026-11-02 — track context menu

The track context menu (sequencer headers and mixer strips) adds `Route to New Bus` / `Send to New FX Track`,
pluralised for a multi-selection, invoking the same registry commands with live keys. Automated:
`TrackRoutingChecks` reads both rows from the hybrid track menu; CTest 5/5 passed. Not driven by hand.
