#include "net.h"
#include <dswifi9.h>
#include <sys/socket.h>
#include <sys/ioctl.h>
#include <netinet/in.h>
#include <arpa/inet.h>
#include <string.h>
#include <stdio.h>

#define NET_PORT        47713
#define NET_MAGIC       0x53445242u   // "BRDS"
#define NET_VERSION     2
#define INPUT_WINDOW    12
#define RING            64
#define TIMEOUT_FRAMES  360           // 6 secondi senza pacchetti = connessione persa

enum {
    PKT_DISCOVER = 1,
    PKT_HELLO    = 2,
    PKT_LOBBY    = 3,
    PKT_START    = 4,
    PKT_INPUT    = 5,
    PKT_BYE      = 6
};

static NetPhase g_phase = NETPH_OFF;
static bool     g_wifiInit = false;
static int      g_sock = -1;
static bool     g_isHost = false;
static bool     g_hasPeer = false;
static struct sockaddr_in g_peer;
static u32      g_localAddr = 0;
static u32      g_subnetBcast = 0;
static int      g_tick = 0;
static int      g_phaseTimer = 0;
static int      g_framesSinceRx = 0;
static char     g_status[48] = "";
static char     g_ipText[20] = "-";

// Lobby
static int  g_localLegend = 0, g_remoteLegend = 1;
static bool g_localReady = false, g_remoteReady = false;

// Avvio partita
static u32  g_matchId = 0;            // partita corrente
static u32  g_lastSeenStart = 0;      // ospite: ultimo START ricevuto
static bool g_startPending = false;
static u32  g_startSeed = 0;
static int  g_startStocks = 3, g_startHostLeg = 0, g_startGuestLeg = 1;
static bool g_startAcked = false;     // host: l'ospite ha iniziato a inviare input

// Lockstep
static u16  g_localKeys[RING];
static u16  g_remoteKeys[RING];
static s32  g_remoteTag[RING];
static s32  g_simFrame = 0;
static s32  g_localNext = 0;
static int  g_stall = 0;

// ---------------------------------------------------------------------------
// Serializzazione
// ---------------------------------------------------------------------------
static inline void put32(u8 *p, u32 v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static inline u32  get32(const u8 *p) { return p[0] | (p[1] << 8) | (p[2] << 16) | ((u32)p[3] << 24); }
static inline void put16(u8 *p, u16 v) { p[0] = v; p[1] = v >> 8; }
static inline u16  get16(const u8 *p) { return p[0] | (p[1] << 8); }

static int beginPacket(u8 *buf, u8 type) {
    put32(buf, NET_MAGIC);
    buf[4] = NET_VERSION;
    buf[5] = type;
    return 6;
}

static void sendTo(const u8 *buf, int len, u32 addrNetOrder) {
    if (g_sock < 0) return;
    struct sockaddr_in to;
    memset(&to, 0, sizeof(to));
    to.sin_family = AF_INET;
    to.sin_port = htons(NET_PORT);
    to.sin_addr.s_addr = addrNetOrder;
    sendto(g_sock, buf, len, 0, (struct sockaddr *)&to, sizeof(to));
}

static void sendToPeer(const u8 *buf, int len) {
    if (!g_hasPeer) return;
    sendTo(buf, len, g_peer.sin_addr.s_addr);
}

static void setStatus(const char *s) {
    strncpy(g_status, s, sizeof(g_status) - 1);
    g_status[sizeof(g_status) - 1] = '\0';
}

static void setPhase(NetPhase p) {
    g_phase = p;
    g_phaseTimer = 0;
}

static void fail(const char *why) {
    setStatus(why);
    setPhase(NETPH_FAILED);
    g_hasPeer = false;
}

// ---------------------------------------------------------------------------
// Avvio / chiusura
// ---------------------------------------------------------------------------
void netStart(void) {
    g_hasPeer = false;
    g_isHost = false;
    g_localReady = g_remoteReady = false;
    g_startPending = false;
    g_ipText[0] = '-'; g_ipText[1] = '\0';

    if (!g_wifiInit) {
        if (!Wifi_InitDefault(INIT_ONLY)) {
            fail("Wi-Fi non disponibile");
            return;
        }
        g_wifiInit = true;
    }
    Wifi_AutoConnect();
    setStatus("Connessione all'access point...");
    setPhase(NETPH_CONNECTING);
}

static void openSocket(void) {
    if (g_sock >= 0) return;
    g_sock = socket(AF_INET, SOCK_DGRAM, 0);
    if (g_sock < 0) { fail("Errore socket"); return; }

    struct sockaddr_in addr;
    memset(&addr, 0, sizeof(addr));
    addr.sin_family = AF_INET;
    addr.sin_port = htons(NET_PORT);
    addr.sin_addr.s_addr = INADDR_ANY;
    if (bind(g_sock, (struct sockaddr *)&addr, sizeof(addr)) < 0) {
        closesocket(g_sock);
        g_sock = -1;
        fail("Errore porta UDP");
        return;
    }
    int one = 1;
    ioctl(g_sock, FIONBIO, &one);
    setsockopt(g_sock, SOL_SOCKET, SO_BROADCAST, &one, sizeof(one));

    struct in_addr gw, mask, dns1, dns2;
    struct in_addr ip = Wifi_GetIPInfo(&gw, &mask, &dns1, &dns2);
    g_localAddr = ip.s_addr;
    g_subnetBcast = (ip.s_addr & mask.s_addr) | ~mask.s_addr;
    strncpy(g_ipText, inet_ntoa(ip), sizeof(g_ipText) - 1);
    g_ipText[sizeof(g_ipText) - 1] = '\0';
}

void netSendBye(void) {
    if (!g_hasPeer) return;
    u8 buf[16];
    int n = beginPacket(buf, PKT_BYE);
    for (int i = 0; i < 3; i++) sendToPeer(buf, n);
}

void netStop(void) {
    netSendBye();
    if (g_sock >= 0) {
        closesocket(g_sock);
        g_sock = -1;
    }
    if (g_wifiInit) Wifi_DisconnectAP();
    g_hasPeer = false;
    setPhase(NETPH_OFF);
}

// ---------------------------------------------------------------------------
// Scelta ruolo
// ---------------------------------------------------------------------------
void netHost(void) {
    if (g_phase != NETPH_CHOOSE) return;
    g_isHost = true;
    g_hasPeer = false;
    setStatus("In attesa di un avversario...");
    setPhase(NETPH_HOSTING);
}

void netSearch(void) {
    if (g_phase != NETPH_CHOOSE) return;
    g_isHost = false;
    g_hasPeer = false;
    setStatus("Ricerca partita sulla rete...");
    setPhase(NETPH_SEARCHING);
}

static void enterCharSelect(void) {
    g_localReady = false;
    g_remoteReady = false;
    g_startPending = false;
    g_framesSinceRx = 0;
    setStatus("Avversario collegato!");
    setPhase(NETPH_CHARSEL);
}

void netBackToChoose(void) {
    if (g_phase == NETPH_INGAME || g_phase == NETPH_CHARSEL) {
        // Fine partita: si torna alla selezione personaggi con lo stesso avversario
        if (g_hasPeer) { enterCharSelect(); return; }
    }
    if (g_sock >= 0) { setStatus("Collegato alla rete"); setPhase(NETPH_CHOOSE); }
}

// ---------------------------------------------------------------------------
// Ricezione
// ---------------------------------------------------------------------------
static bool fromPeer(const struct sockaddr_in *from) {
    return g_hasPeer && from->sin_addr.s_addr == g_peer.sin_addr.s_addr;
}

static void handlePacket(const u8 *buf, int len, const struct sockaddr_in *from) {
    if (len < 6 || get32(buf) != NET_MAGIC || buf[4] != NET_VERSION) return;
    if (from->sin_addr.s_addr == g_localAddr) return;   // il nostro stesso broadcast
    u8 type = buf[5];
    const u8 *p = buf + 6;
    int plen = len - 6;

    if (type == PKT_DISCOVER) {
        if (g_isHost && (g_phase == NETPH_HOSTING || fromPeer(from))) {
            if (!g_hasPeer) {
                g_peer = *from;
                g_peer.sin_port = htons(NET_PORT);
                g_hasPeer = true;
                enterCharSelect();
            }
            u8 out[8];
            int n = beginPacket(out, PKT_HELLO);
            sendToPeer(out, n);
        }
        return;
    }

    if (type == PKT_HELLO) {
        if (!g_isHost && g_phase == NETPH_SEARCHING) {
            g_peer = *from;
            g_peer.sin_port = htons(NET_PORT);
            g_hasPeer = true;
            enterCharSelect();
        }
        return;
    }

    if (!fromPeer(from)) return;
    g_framesSinceRx = 0;

    switch (type) {
        case PKT_LOBBY:
            if (plen >= 2 && g_phase == NETPH_CHARSEL) {
                g_remoteLegend = p[0];
                g_remoteReady = (p[1] != 0);
            }
            break;

        case PKT_START:
            if (!g_isHost && plen >= 11 && g_phase == NETPH_CHARSEL) {
                u32 id = get32(p);
                if (id != g_lastSeenStart) {
                    g_lastSeenStart = id;
                    g_matchId = id;
                    g_startSeed = get32(p + 4);
                    g_startStocks = p[8];
                    g_startHostLeg = p[9];
                    g_startGuestLeg = p[10];
                    g_startPending = true;
                    setPhase(NETPH_INGAME);
                }
            }
            break;

        case PKT_INPUT:
            if (plen >= 9 && g_phase == NETPH_INGAME && get32(p) == g_matchId) {
                if (g_isHost) g_startAcked = true;
                s32 first = (s32)get32(p + 4);
                int count = p[8];
                if (count > INPUT_WINDOW || plen < 9 + count * 2) break;
                for (int i = 0; i < count; i++) {
                    s32 f = first + i;
                    if (f < g_simFrame) continue;          // gia' simulato
                    if (f >= g_simFrame + RING - 8) break;  // troppo avanti (non dovrebbe accadere)
                    g_remoteKeys[f & (RING - 1)] = get16(p + 9 + i * 2);
                    g_remoteTag[f & (RING - 1)] = f;
                }
            }
            break;

        case PKT_BYE:
            fail("L'avversario ha lasciato la partita");
            break;
    }
}

// ---------------------------------------------------------------------------
// Aggiornamento per frame
// ---------------------------------------------------------------------------
void netPoll(void) {
    g_tick++;
    g_phaseTimer++;

    if (g_phase == NETPH_OFF || g_phase == NETPH_FAILED) return;

    if (g_phase == NETPH_CONNECTING) {
        int st = Wifi_AssocStatus();
        if (st == ASSOCSTATUS_ASSOCIATED) {
            openSocket();
            if (g_phase == NETPH_FAILED) return;
            setStatus("Collegato alla rete");
            setPhase(NETPH_CHOOSE);
        } else if ((st == ASSOCSTATUS_DISCONNECTED && g_phaseTimer > 120) || g_phaseTimer > 60 * 30) {
            fail("Impossibile collegarsi all'access point");
        }
        return;
    }

    if (g_sock < 0) return;

    // Ricezione non bloccante
    u8 buf[96];
    for (int guard = 0; guard < 32; guard++) {
        struct sockaddr_in from;
        socklen_t flen = sizeof(from);
        int n = recvfrom(g_sock, buf, sizeof(buf), 0, (struct sockaddr *)&from, &flen);
        if (n <= 0) break;
        handlePacket(buf, n, &from);
        if (g_phase == NETPH_FAILED) return;
    }

    // Invii periodici
    if (g_phase == NETPH_SEARCHING && (g_tick % 20) == 0) {
        u8 out[8];
        int n = beginPacket(out, PKT_DISCOVER);
        sendTo(out, n, INADDR_BROADCAST);
        if (g_subnetBcast != 0 && g_subnetBcast != INADDR_BROADCAST) sendTo(out, n, g_subnetBcast);
    }

    if (g_phase == NETPH_CHARSEL && (g_tick % 6) == 0) {
        u8 out[16];
        int n = beginPacket(out, PKT_LOBBY);
        out[n++] = (u8)g_localLegend;
        out[n++] = g_localReady ? 1 : 0;
        sendToPeer(out, n);
    }

    if (g_phase == NETPH_INGAME && g_isHost && !g_startAcked && (g_tick % 8) == 0) {
        u8 out[24];
        int n = beginPacket(out, PKT_START);
        put32(out + n, g_matchId); n += 4;
        put32(out + n, g_startSeed); n += 4;
        out[n++] = (u8)g_startStocks;
        out[n++] = (u8)g_startHostLeg;
        out[n++] = (u8)g_startGuestLeg;
        sendToPeer(out, n);
    }

    // Timeout
    if (g_hasPeer && (g_phase == NETPH_CHARSEL || g_phase == NETPH_INGAME)) {
        g_framesSinceRx++;
        if (g_framesSinceRx > TIMEOUT_FRAMES) fail("Connessione persa");
    }
}

// ---------------------------------------------------------------------------
// Lobby
// ---------------------------------------------------------------------------
void netSetLocalSelection(int legend, bool ready) {
    g_localLegend = legend;
    g_localReady = ready;
}
int  netRemoteLegend(void) { return g_remoteLegend; }
bool netRemoteReady(void)  { return g_remoteReady; }

bool netHostTryStart(int stocks, u32 seed) {
    if (!g_isHost || g_phase != NETPH_CHARSEL) return false;
    if (!g_localReady || !g_remoteReady) return false;
    g_matchId++;
    if (g_matchId == 0) g_matchId = 1;
    g_startSeed = seed;
    g_startStocks = stocks;
    g_startHostLeg = g_localLegend;
    g_startGuestLeg = g_remoteLegend;
    g_startAcked = false;
    g_startPending = true;
    setPhase(NETPH_INGAME);
    return true;
}

bool netConsumeMatchStart(u32 *seed, int *stocks, int *hostLegend, int *guestLegend) {
    if (!g_startPending) return false;
    g_startPending = false;
    *seed = g_startSeed;
    *stocks = g_startStocks;
    *hostLegend = g_startHostLeg;
    *guestLegend = g_startGuestLeg;
    return true;
}

// ---------------------------------------------------------------------------
// Lockstep
// ---------------------------------------------------------------------------
void netMatchBegin(void) {
    g_simFrame = 0;
    g_localNext = NET_INPUT_DELAY;
    g_stall = 0;
    for (int i = 0; i < RING; i++) {
        g_localKeys[i] = 0;
        g_remoteKeys[i] = 0;
        g_remoteTag[i] = -1;
    }
    // I primi NET_INPUT_DELAY frame sono "nessun tasto" per entrambi
    for (int f = 0; f < NET_INPUT_DELAY; f++) g_remoteTag[f] = f;
    g_framesSinceRx = 0;
}

static void sendInputWindow(void) {
    s32 first = g_localNext - INPUT_WINDOW;
    if (first < 0) first = 0;
    int count = g_localNext - first;
    if (count <= 0) return;
    u8 out[16 + INPUT_WINDOW * 2];
    int n = beginPacket(out, PKT_INPUT);
    put32(out + n, g_matchId); n += 4;
    put32(out + n, (u32)first); n += 4;
    out[n++] = (u8)count;
    for (int i = 0; i < count; i++) {
        put16(out + n, g_localKeys[(first + i) & (RING - 1)]);
        n += 2;
    }
    sendToPeer(out, n);
}

bool netSubmitLocalKeys(u16 keys) {
    bool consumed = false;
    if (g_phase != NETPH_INGAME) return false;
    if (g_localNext < g_simFrame + NET_INPUT_DELAY) {
        g_localKeys[g_localNext & (RING - 1)] = keys;
        g_localNext++;
        consumed = true;
    }
    sendInputWindow();     // ogni frame, anche in attesa: ripete gli ultimi input
    return consumed;
}

bool netGetFrameInputs(u16 *p0Keys, u16 *p1Keys) {
    if (g_phase != NETPH_INGAME) return false;
    int slot = g_simFrame & (RING - 1);
    if (g_remoteTag[slot] != g_simFrame || g_localNext <= g_simFrame) {
        g_stall++;
        return false;
    }
    g_stall = 0;
    u16 local = g_localKeys[slot];
    u16 remote = g_remoteKeys[slot];
    if (g_isHost) { *p0Keys = local;  *p1Keys = remote; }
    else          { *p0Keys = remote; *p1Keys = local;  }
    return true;
}

void netAdvanceFrame(void) { g_simFrame++; }
int  netStallFrames(void)  { return g_stall; }

// ---------------------------------------------------------------------------
NetPhase    netGetPhase(void)   { return g_phase; }
bool        netIsHost(void)     { return g_isHost; }
int         netLocalIndex(void) { return g_isHost ? 0 : 1; }
const char *netStatusText(void) { return g_status; }
const char *netLocalIp(void)    { return g_ipText; }
bool        netLobbyShowsCharacters(void) { return g_phase == NETPH_CHARSEL; }
