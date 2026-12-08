# BrawlDS

> ⚠️ **Versione beta – progetto ancora incompleto.** Il gioco è in sviluppo: possono esserci bug, contenuti mancanti e parti non ancora testate su hardware reale (in particolare il gioco Wi‑Fi tra due DS). Segnalazioni e contributi sono benvenuti!

**BrawlDS** è un platform fighter 1v1 open source per **Nintendo DS**, scritto in C con devkitPro (libnds + calico + dswifi).
Due leggende si sfidano su arene sospese: l'obiettivo è accumulare danno sull'avversario e scagliarlo fuori dallo schermo.

> *English:* **Beta, work in progress.** BrawlDS is an open source 1v1 platform fighter for the Nintendo DS, written in C with devkitPro. It features 24 directional moves, local multiplayer, CPU opponents and Wi‑Fi play between two DS consoles.

## Caratteristiche

- **24 mosse direzionali**: 6 direzioni distinte (neutro, avanti, su, giù, diagonale su‑avanti, diagonale giù‑avanti) × terra/aria × attacco leggero/pesante, ognuna con tempi, hitbox, angolo di lancio e animazione propri.
- **4 leggende** con statistiche diverse (Attacco, Destrezza, Difesa, Velocità): Halvard, Asterion, Vesper e Skoll.
- **3 arene**: Valholm, Fangwild e Twilight Grove.
- **Modalità**: 1P contro CPU (3 difficoltà), 2P sullo stesso DS, Allenamento e **1v1 Wi‑Fi tra due DS**.
- Aggrappo ai bordi, salti multipli, wall jump, schivate direzionali, gravity cancel, armi da raccogliere e lanciare.
- Rendering 3D hardware con sprite ombreggiati proceduralmente, scie d'attacco, screen shake e audio PCM.

## Comandi

| Tasto | Azione |
|---|---|
| Croce direzionale | Movimento / direzione dell'attacco |
| B | Salto (fino a 3) |
| Giù + B | Scendi da una piattaforma attraversabile |
| Y + direzione | Attacco leggero |
| X + direzione | Attacco pesante (signature) |
| A | Raccogli / lancia l'arma |
| R / L | Schivata (in aria: + X per gravity cancel) |
| START | Pausa (offline) |
| SELECT + START | Abbandona la partita online |

In modalità **2P stesso DS**, il giocatore 2 si muove con Y/A/X/B e attacca toccando il touch screen (sinistra = leggero, destra = pesante).

## Gioco Wi‑Fi tra due DS

1. Installa la **stessa ROM** su entrambi i DS.
2. Entrambi i DS devono avere salvata una connessione nelle impostazioni **Nintendo WFC** verso lo **stesso access point** (router o hotspot del telefono). Il DS originale supporta solo reti aperte o WEP.
3. Dal menu scegli **1v1 Wi‑Fi (2 DS)**: su un DS seleziona *Ospita partita*, sull'altro *Cerca partita*.
4. Scegliete le leggende: la partita parte quando entrambi sono pronti.

Il gioco usa un **lockstep deterministico** su UDP: i due DS eseguono la stessa simulazione e si scambiano solo i tasti premuti (4 frame di ritardo d'ingresso, ogni pacchetto ripete gli ultimi 12 frame).
La comunicazione wireless locale diretta DS‑DS non è ancora supportata dal toolchain, per questo serve un access point comune. L'access point non deve isolare i dispositivi tra loro (*AP/client isolation*).

## Compilazione

Requisiti: [devkitPro](https://devkitpro.org/wiki/Getting_Started) con il gruppo `nds-dev` (devkitARM, libnds, calico, dswifi).

```sh
make          # produce BrawlDS.nds
make clean    # rimuove i file di build
```

Se devkitPro non è installato nel percorso predefinito (`C:/devkitPro` su Windows, `/opt/devkitpro` altrove), imposta la variabile d'ambiente `DEVKITPRO`.

> **Windows:** se la compilazione fallisce con *"Cannot create temporary file in C:\WINDOWS\"*, imposta `TMP` e `TEMP` su una cartella scrivibile (es. `%LOCALAPPDATA%\Temp`) prima di lanciare `make`.

La ROM gira su DS/DSi/3DS tramite flashcart o CFW e negli emulatori (melonDS, DeSmuME). Per il gioco Wi‑Fi in emulatore è consigliato melonDS.

## Struttura del codice

```
source/
  main.c       ciclo principale, menu, input e gioco in rete (lockstep)
  physics.c    leggende, arene, tabella delle 24 mosse, fisica, colpi, IA della CPU
  render.c     rendering 3D (arena, personaggi, armi, scie, HUD) e schermo inferiore
  textures.c   sprite compressi RLE + pipeline di shading procedurale e filtro 2x
  net.c        Wi‑Fi, ricerca partita, lobby e scambio input UDP
  sound.c      effetti sonori PCM generati
  game.h       strutture dati e costanti di gioco
```

Le mosse sono definite in una tabella (`MOVES` in `physics.c`): per aggiungerne o bilanciarle basta modificare frame, hitbox, danni e angoli.

## Contribuire

Segnalazioni e pull request sono benvenute! Per modifiche grandi apri prima una issue per discuterne.
Tieni presente che il gioco in rete richiede che la simulazione sia **deterministica**: non usare `rand()` o input locali nel codice di rendering (usa il generatore `fxRand()` in `render.c`).

## Licenza

Distribuito con licenza **MIT**: vedi [LICENSE](LICENSE).

BrawlDS è un progetto indipendente e non è affiliato a, né approvato da, Nintendo o altri editori. Nintendo DS è un marchio di Nintendo.
