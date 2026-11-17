# Prova di fattibilità Tracktion Engine

Valutazione isolata per decidere il motore della DAW. Non sostituisce ancora `composer::MidiClip` e non costituisce una DAW utilizzabile.

## Revisioni

- Tracktion Engine 3.5.0: `8032dfed601176ac3fbf25b4f08ca298c54835ce`.
- JUCE 9.0.5 indicato dal suo submodule: `7ff644f65d7daa1428c34b9738ebb5c449dc9172`.
- Il primo tentativo con `/Users/arcy/dev/JUCE` (9.0.3) fallisce: manca `juce::LookAndFeel::createAlertWindowForOptions`, richiamato da Tracktion in `tracktion_ParameterControlMappings.cpp` e `tracktion_WaveAudioClip.cpp`.
- Non sono state applicate patch a JUCE o Tracktion. Il checkout JUCE globale resta intatto.

## Risultato — 24 ottobre 2026

Build Debug della coppia ufficiale riuscita con AppleClang 21 su macOS. `TracktionFeasibility` passa, includendo il rendering offline; il test `MidiEditing` della build principale con JUCE 9.0.3 continua a passare. Questo dimostra la fattibilità del backend per i casi sotto, non completa il goal della DAW.

La prova ha evidenziato due comportamenti da rispettare nell'integrazione:

- **Media prima del primo salvataggio:** la scelta automatica di un percorso relativo usa il nome del file Edit ancora inesistente come una cartella. La prova imposta `SourceFileReference::PathStyle::alwaysAbsolute` in questa fase e verifica l'originale prima del salvataggio e dopo la riapertura. Nella futura app questa regola deve appartenere all'importazione dei media. Gestione e portabilità del progetto completo restano da implementare.
- **Note-off di playback:** Tracktion anticipa di 100 microsecondi gli eventi note-off per ordinare note adiacenti. Le durate nel modello restano integre; il test distingue durata salvata ed evento di playback invece di assumere che siano identici.

All'avvio il sistema segnala `CoreMIDI error ... ffffd5af`. I dispositivi sono disabilitati nella prova; la generazione degli eventi e il rendering offline passano comunque. Questo messaggio non costituisce una verifica del routing MIDI nativo.

## Riproduzione

Con il checkout Tracktion alla revisione sopra e il suo submodule JUCE inizializzato via HTTPS:

```sh
rtk proxy cmake -S . -B build-tracktion-matched -DCMAKE_BUILD_TYPE=Debug -DJUCE_SOURCE_DIR="$PWD/.dependencies/tracktion_engine/modules/juce" -DTRACKTION_ENGINE_SOURCE_DIR="$PWD/.dependencies/tracktion_engine"
rtk proxy cmake --build build-tracktion-matched --target TracktionProbe --parallel 4
rtk proxy ctest --test-dir build-tracktion-matched -R TracktionFeasibility --output-on-failure
```

La configurazione principale continua a funzionare senza impostare `TRACKTION_ENGINE_SOURCE_DIR`.

Since D87 the app hosts ARA 2 plugins, so configuring with `TRACKTION_ENGINE_SOURCE_DIR` also requires
`-DARA_SDK_DIR="$PWD/.dependencies/ARA_SDK"` (the checkout described under "ARA 2 probe (E02)" below); the
configure step stops with a message when it is missing.

## Cosa deve dimostrare la prova

Il programma crea file, preferenze e cache in una cartella temporanea univoca e la rimuove alla fine. Non apre dispositivi audio o MIDI.

1. Creazione di un `Edit` Tracktion con tre tracce: piano, archi e riferimento audio.
2. Inserimento di un accordo e di una nota sostenuta; modifica di inizio e durata con un singolo undo/redo.
3. Inserimento di una clip audio con un intervallo più corto dell'originale.
4. Salvataggio su disco, distruzione dell'Edit e riapertura tramite API Tracktion.
5. Conservazione di tracce, note, velocity, timing e riferimento audio; confronto byte per byte dell'originale audio.
6. Conversione delle note ripristinate in eventi MIDI note-on/note-off con tempi in secondi.
7. Rendering audio offline dell'Edit ripristinato: sample rate e durata corretti, segnale dentro la clip e silenzio fuori.

## Limiti

Il rendering offline non prova trasporto in tempo reale, jitter, dispositivi MIDI, ascolto o usabilità del piano roll. Le parti MIDI non vengono sintetizzate. Nessuna verifica Windows eseguita. Distribuzione e scelta di una licenza restano aperte: Tracktion ha licenza GPLv3 o commerciale, separata da JUCE; si rimanda ai file di licenza ufficiali delle revisioni usate. Nessun acquisto o pubblicazione fa parte di questa prova.

## ARA 2 probe (E02) — 14 November 2026

Spec: [E02](../../Specs/E02-ARA-Probe.md). Target `TracktionAraProbe`, built only when `ARA_SDK_DIR` is set.

### Revisions

- ARA SDK `releases/2.3.0`: `0005c532bb03eb210e7bb490329fc6d7ba1792c7`, with `ARA_API`
  `65ec5c43b943a48cb5446f448a0492db6af8534b` and `ARA_Library` `d18a6a5e489816316be84a9de0eaf7307bc1abe4`
  (Apache 2.0). `ARA_Examples` is not needed and not checked out.
- Melodyne 5.4.2 VST3, Tracktion Engine and JUCE as above. No Tracktion or JUCE source was patched.

### Reproduce

```sh
rtk proxy git clone --depth 1 --branch releases/2.3.0 https://github.com/Celemony/ARA_SDK.git .dependencies/ARA_SDK
rtk proxy git -C .dependencies/ARA_SDK submodule update --init --depth 1 ARA_API ARA_Library
rtk proxy cmake -S . -B build-tracktion-matched -DARA_SDK_DIR="$PWD/.dependencies/ARA_SDK"
rtk proxy cmake --build build-tracktion-matched --target TracktionAraProbe --parallel 8
rtk proxy ctest --test-dir build-tracktion-matched -R TracktionAra --output-on-failure
build-tracktion-matched/Research/TracktionProbe/TracktionAraProbe_artefacts/Debug/TracktionAraProbe --gui
```

### Automated result (headless, about 5 s)

1. PASS — Melodyne 5.4.2 scans as VST3 with the ARA extension.
2. PASS — the clip enters ARA mode; document `com.celemony.ara.chunk.13`, one playback region. Tracktion
   only accepts factories that support ARA 2.0 final.
3. PASS — three notes read back after 0.06 s: C4@0.00, E4@1.30, G4@2.60, matching the fixture.
4. PASS — offline render is audible from 1.001 s to 4.797 s, where the clip sits.
5. PASS — after save, destroy and reopen the same three notes are available at once and no analysis runs.
6. PASS — a clip moved to 2 s renders from 2.001 s. After 120 to 60 bpm the beat-anchored clip sits at
   4 s and renders from 4.001 s with unchanged length; the ARA document stays valid.

### Findings for D87

- Two flags are required: `TRACKTION_ENABLE_ARA=1` and `JUCE_PLUGINHOST_ARA=1`. Without the JUCE flag
  the scan never sets `hasARAExtension` and Tracktion lists no ARA plugin. `juce_set_ara_sdk_path` adds
  the SDK include path to every JUCE target in the build; the flags stay per target.
- Tracktion's ARA host includes VST3 interfaces by SDK-relative path, so the target needs JUCE's bundled
  `VST3_SDK` directory on its include path.
- An ARA clip must call `setUsesProxy(false)`. With proxies on, `usesTimeStretchedProxy()` is true for
  ARA and a stretch-proxy job starts whose `TimeStretcher` cannot initialise in ARA mode
  (`tracktion_AudioClipBase.cpp:2141`); the job never ends, engine shutdown waits about 35 s, kills
  threads by force and leaks. With proxies off the run is clean: no assertion, no leak.
- Melodyne must be scanned in process or by a scanner the app owns; the probe disables Tracktion's
  separate scanning process because a console probe cannot relaunch itself as the scanner.
- The plugin editor needs a `UIBehaviour::createPluginWindow`; the probe reuses Tracktion's example
  `PluginWindow.h`. Composer's own plugin window must serve ARA instances too.
- ARA state lives in the Edit state and survives save/reopen without extra code.

### Limits

Criterion 5 was run without user edits in Melodyne, so it proves the archive round trip of the analysis,
not of edited notes. Criterion 6 proves position and tempo-driven placement through the render; whether
Melodyne's own bar ruler follows the tempo is only visible in its editor. The `--gui` checks (notes visible in Melodyne's editor, audible
pitch edit, transport follow) were confirmed by the user on screen and by ear, not by an automated test.
AU ARA, Windows and other ARA plugins were not run.
