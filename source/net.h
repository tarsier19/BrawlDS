#ifndef NET_H
#define NET_H

#include <nds.h>
#include <stdbool.h>

// ---------------------------------------------------------------------------
// Gioco in rete 1v1 tra due Nintendo DS (stessa cartuccia/ROM su entrambi).
//
// Il toolchain (calico/dswifi) non supporta ancora la comunicazione wireless locale
// diretta DS-DS: entrambe le console si collegano allo STESSO access point Wi-Fi
// (impostazioni Nintendo WFC salvate nel firmware) e si scambiano pacchetti UDP.
// Un DS "ospita" e l'altro lo trova automaticamente con un broadcast sulla rete locale.
//
// La partita usa il "lockstep" deterministico: i due DS eseguono la stessa identica
// simulazione e si scambiano solo i tasti premuti a ogni frame (con 4 frame di ritardo
// d'ingresso per assorbire la latenza). Ogni pacchetto ripete gli ultimi 12 frame,
// quindi la perdita di qualche pacchetto non causa problemi.
// ---------------------------------------------------------------------------

#define NET_INPUT_DELAY 4

typedef enum {
    NETPH_OFF = 0,
    NETPH_CONNECTING,   // collegamento all'access point in corso
    NETPH_CHOOSE,       // collegato: scegli se ospitare o cercare una partita
    NETPH_HOSTING,      // in attesa di un avversario
    NETPH_SEARCHING,    // ricerca di un DS che ospita
    NETPH_CHARSEL,      // collegati: selezione personaggi
    NETPH_INGAME,       // partita in corso (lockstep)
    NETPH_FAILED        // errore / connessione persa
} NetPhase;

void      netStart(void);                 // avvia Wi-Fi e connessione all'AP
void      netStop(void);                  // chiude tutto
void      netPoll(void);                  // da chiamare una volta per frame
NetPhase  netGetPhase(void);
bool      netIsHost(void);
int       netLocalIndex(void);            // 0 = host (P1), 1 = ospite (P2)
const char *netStatusText(void);
const char *netLocalIp(void);
bool      netLobbyShowsCharacters(void);

// Lobby / scelta ruolo
void netHost(void);
void netSearch(void);
void netBackToChoose(void);

// Selezione personaggi online
void netSetLocalSelection(int legend, bool ready);
int  netRemoteLegend(void);
bool netRemoteReady(void);
// Solo host: se entrambi pronti invia l'avvio della partita. Ritorna true se la partita parte.
bool netHostTryStart(int stocks, u32 seed);
// Entrambi: ritorna true una volta quando arriva/parte l'avvio. Restituisce i parametri.
bool netConsumeMatchStart(u32 *seed, int *stocks, int *hostLegend, int *guestLegend);

// Lockstep in partita
void netMatchBegin(void);                         // azzera i buffer input
bool netSubmitLocalKeys(u16 keys);                // true se i tasti sono stati usati per un nuovo frame
bool netGetFrameInputs(u16 *p0Keys, u16 *p1Keys); // input del prossimo frame da simulare
void netAdvanceFrame(void);                       // segna il frame come simulato
void netSendBye(void);
int  netStallFrames(void);                        // frame consecutivi in attesa dell'altro DS

#endif // NET_H
