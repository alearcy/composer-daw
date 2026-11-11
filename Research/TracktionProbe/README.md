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
