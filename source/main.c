#include <nds.h>
#include <stdlib.h>
#include <math.h>
#include "game.h"
#include "sound.h"
#include "physics.h"
#include "render.h"
#include "net.h"

GameContext g_game;

static bool isOnSoftPlatform(const Fighter *f) {
    if (!f->onGround) return false;
    const StageInfo *st = &STAGES[g_game.stage];
    for (int i = 0; i < st->platformCount; i++) {
        const Platform *p = &st->platforms[i];
        if (p->isSoft && f->x + f->w > p->x && f->x < p->x + p->w &&
            fabsf((f->y + f->h) - p->y) < 1.0f) return true;
    }
    return false;
}

// Comandi standard (1P vs CPU, Allenamento e gioco in rete). Le 8 direzioni del D-Pad
// tenute al momento dell'attacco scelgono la mossa: neutro, avanti, su, giu', e le
// diagonali su-avanti / giu'-avanti, sia a terra che in aria, leggero (Y) o pesante (X).
static void handleStandardInput(Fighter *p1, u32 held, u32 down) {
    const LegendInfo *leg = &LEGENDS[p1->legend];
    float moveSpd = 2.05f + (leg->spd * 0.12f);

    bool upH    = (held & KEY_UP) != 0;
    bool downH  = (held & KEY_DOWN) != 0;
    bool leftH  = (held & KEY_LEFT) != 0;
    bool rightH = (held & KEY_RIGHT) != 0;

    if (g_game.mode == MODE_2P_LOCAL && p1->id == 0) {
        if (p1->onLedge) {
            if (down & KEY_UP) performJump(p1);
            else if (down & KEY_DOWN) releaseLedge(p1, false);
            else if ((p1->ledgeDir == 1 && rightH) || (p1->ledgeDir == -1 && leftH)) releaseLedge(p1, true);
            else if ((p1->ledgeDir == 1 && leftH)  || (p1->ledgeDir == -1 && rightH)) releaseLedge(p1, false);
            else if (down & KEY_L) {
                queueFighterAction(p1, BUF_LIGHT, false, false, leftH, rightH);
                handleWeaponAction(p1);
            } else if (down & KEY_R) {
                queueFighterAction(p1, BUF_DODGE, false, false, leftH, rightH);
            }
            return;
        }

        if (p1->hitstunTimer == 0 && p1->dodgeTimer == 0) {
            if (leftH)  { p1->vx = -moveSpd; p1->facing = -1; }
            if (rightH) { p1->vx =  moveSpd; p1->facing =  1; }
            if (downH) {
                if (p1->onGround) p1->dropThroughTimer = 10;
                else if (p1->vy > 0) p1->vy += 0.32f;
            }
            if (down & KEY_UP) queueFighterAction(p1, BUF_JUMP, upH, downH, leftH, rightH);
            if (down & KEY_L) {
                queueFighterAction(p1, BUF_LIGHT, upH, downH, leftH, rightH);
                handleWeaponAction(p1);
            }
            if (down & KEY_R) queueFighterAction(p1, BUF_DODGE, upH, downH, leftH, rightH);
        }
        return;
    }

    // Gestione dedicata quando il giocatore e' aggrappato al bordo della mappa (Ledge Hang)
    if (p1->onLedge) {
        if ((down & KEY_B) || (down & KEY_UP)) {
            performJump(p1);
        } else if (down & KEY_DOWN) {
            releaseLedge(p1, false);
        } else if ((p1->ledgeDir == 1 && (down & KEY_RIGHT)) || (p1->ledgeDir == -1 && (down & KEY_LEFT))) {
            releaseLedge(p1, true); // Risale sul bordo!
        } else if ((p1->ledgeDir == 1 && (down & KEY_LEFT)) || (p1->ledgeDir == -1 && (down & KEY_RIGHT))) {
            releaseLedge(p1, false); // Si lascia cadere dal bordo
        } else if (down & KEY_Y) {
            queueFighterAction(p1, BUF_LIGHT, upH, downH, leftH, rightH);
        } else if (down & KEY_X) {
            queueFighterAction(p1, BUF_HEAVY, upH, downH, leftH, rightH);
        } else if (down & KEY_A) {
            handleWeaponAction(p1);
        } else if ((down & KEY_R) || (down & KEY_L)) {
            queueFighterAction(p1, BUF_DODGE, upH, downH, leftH, rightH);
        }
        return;
    }

    // Controlli standard 1P (vs CPU o Allenamento) con Input Buffering a 6 frame
    if (p1->hitstunTimer == 0 && p1->dodgeTimer == 0 && p1->attackTimer == 0) {
        if (leftH) {
            p1->vx = -moveSpd;
            p1->facing = -1;
        }
        if (rightH) {
            p1->vx = moveSpd;
            p1->facing = 1;
        }
        // GIU' in aria = caduta rapida (a terra GIU' serve per gli attacchi bassi)
        if (downH && !p1->onGround && p1->vy > 0) {
            p1->vy += 0.32f;
        }
    }

    // Salto con B (SU resta libero per gli attacchi verso l'alto e le diagonali).
    // GIU' + B su una piattaforma attraversabile = scendi dalla piattaforma.
    if (down & KEY_B) {
        if (downH && isOnSoftPlatform(p1)) {
            p1->dropThroughTimer = 10;
        } else {
            queueFighterAction(p1, BUF_JUMP, upH, downH, leftH, rightH);
        }
    }
    if (down & KEY_Y) {
        queueFighterAction(p1, BUF_LIGHT, upH, downH, leftH, rightH);
    }
    if (down & KEY_X) {
        queueFighterAction(p1, BUF_HEAVY, upH, downH, leftH, rightH);
    }
    if (down & KEY_A) {
        queueFighterAction(p1, BUF_WEAPON, upH, downH, leftH, rightH);
    }
    if ((down & KEY_R) || (down & KEY_L)) {
        queueFighterAction(p1, BUF_DODGE, upH, downH, leftH, rightH);
    }
}

static void handlePlayer2LocalInput(u32 held, u32 down, touchPosition touch) {
    Fighter *p2 = &g_game.fighters[1];
    const LegendInfo *leg = &LEGENDS[p2->legend];
    float moveSpd = 2.05f + (leg->spd * 0.12f);

    bool upH    = (held & KEY_X) != 0;
    bool downH  = (held & KEY_B) != 0;
    bool leftH  = (held & KEY_Y) != 0;
    bool rightH = (held & KEY_A) != 0;

    if (p2->onLedge) {
        if (down & KEY_X) performJump(p2);
        else if (down & KEY_B) releaseLedge(p2, false);
        else if ((p2->ledgeDir == 1 && rightH) || (p2->ledgeDir == -1 && leftH)) releaseLedge(p2, true);
        else if (down & KEY_TOUCH) {
            queueFighterAction(p2, (touch.px < 128) ? BUF_LIGHT : BUF_HEAVY, false, false, leftH, rightH);
        }
        return;
    }

    if (p2->hitstunTimer == 0 && p2->dodgeTimer == 0 && p2->attackTimer == 0) {
        if (leftH)  { p2->vx = -moveSpd; p2->facing = -1; }
        if (rightH) { p2->vx =  moveSpd; p2->facing =  1; }
        if (downH) {
            if (p2->onGround) p2->dropThroughTimer = 10;
            else if (p2->vy > 0) p2->vy += 0.32f;
        }
    }
    if (down & KEY_X) {
        queueFighterAction(p2, BUF_JUMP, upH, downH, leftH, rightH);
    }
    if (down & KEY_TOUCH) {
        if (touch.px < 128) {
            queueFighterAction(p2, BUF_LIGHT, upH, downH, leftH, rightH);
            handleWeaponAction(p2);
        } else {
            queueFighterAction(p2, BUF_HEAVY, upH, downH, leftH, rightH);
        }
    }
}

// ---------------------------------------------------------------------------
// Gioco in rete
// ---------------------------------------------------------------------------
#define NET_KEY_MASK 0x0FFF   // A B SELECT START DESTRA SINISTRA SU GIU' R L X Y

static u16 g_netPrevKeys[2];
static u16 g_netPendingPress = 0;

static void leaveNetToTitle(void) {
    netStop();
    g_game.state = STATE_TITLE;
    g_game.mode = MODE_1P_CPU;
    g_game.menuCursor = 0;
}

static void startNetMatch(u32 seed, int stocks, int hostLegend, int guestLegend) {
    g_game.mode = MODE_NET;
    g_game.stage = STAGE_VALHOLM;
    g_game.startingStocks = stocks;
    g_game.p1SelectCursor = hostLegend;
    g_game.p2SelectCursor = guestLegend;
    g_game.fighters[0].legend = (LegendId)hostLegend;
    g_game.fighters[1].legend = (LegendId)guestLegend;
    srand(seed);                    // stessa sequenza casuale su entrambi i DS
    initMatch();
    g_game.state = STATE_COUNTDOWN;
    g_netPrevKeys[0] = g_netPrevKeys[1] = 0;
    g_netPendingPress = 0;
    netMatchBegin();
    playSfx(SFX_MENU_SELECT);
}

// Un passo di simulazione deterministica con gli input di entrambi i DS
static void netSimulateFrame(u16 k0, u16 k1) {
    u16 keys[2] = { k0, k1 };
    if (g_game.state == STATE_COUNTDOWN) {
        if (g_game.countdownTimer % 50 == 0) playSfx(SFX_COUNTDOWN);
        g_game.countdownTimer--;
        if (g_game.countdownTimer <= 0) {
            playSfx(SFX_MENU_SELECT);
            g_game.state = STATE_PLAYING;
        }
    } else if (g_game.state == STATE_PLAYING) {
        for (int i = 0; i < 2; i++) {
            u16 down = keys[i] & ~g_netPrevKeys[i];
            handleStandardInput(&g_game.fighters[i], keys[i], down);
        }
        updateMatchPhysics();
    }
    g_netPrevKeys[0] = k0;
    g_netPrevKeys[1] = k1;
}

static void updateNetLobby(u32 down, u32 held) {
    NetPhase ph = netGetPhase();
    int me = netLocalIndex();

    if (ph == NETPH_FAILED || ph == NETPH_CONNECTING) {
        if (down & (KEY_B | KEY_A | KEY_START)) {
            playSfx(SFX_MENU_MOVE);
            leaveNetToTitle();
        }
        return;
    }

    if (ph == NETPH_CHOOSE) {
        if (down & (KEY_UP | KEY_DOWN)) {
            g_game.menuCursor = 1 - g_game.menuCursor;
            playSfx(SFX_MENU_MOVE);
        }
        if (down & KEY_A) {
            playSfx(SFX_MENU_SELECT);
            if (g_game.menuCursor == 0) netHost(); else netSearch();
        }
        if (down & KEY_B) {
            playSfx(SFX_MENU_MOVE);
            leaveNetToTitle();
        }
        return;
    }

    if (ph == NETPH_HOSTING || ph == NETPH_SEARCHING) {
        if (down & KEY_B) {
            playSfx(SFX_MENU_MOVE);
            netBackToChoose();
            g_game.menuCursor = 0;
        }
        return;
    }

    if (ph == NETPH_CHARSEL) {
        int *myCursor    = (me == 0) ? &g_game.p1SelectCursor : &g_game.p2SelectCursor;
        int *theirCursor = (me == 0) ? &g_game.p2SelectCursor : &g_game.p1SelectCursor;
        bool *myReady    = (me == 0) ? &g_game.p1Ready : &g_game.p2Ready;
        bool *theirReady = (me == 0) ? &g_game.p2Ready : &g_game.p1Ready;

        if (!*myReady) {
            if (down & KEY_LEFT) {
                *myCursor = (*myCursor + LEGEND_COUNT - 1) % LEGEND_COUNT;
                playSfx(SFX_MENU_MOVE);
            }
            if (down & KEY_RIGHT) {
                *myCursor = (*myCursor + 1) % LEGEND_COUNT;
                playSfx(SFX_MENU_MOVE);
            }
            if (down & KEY_A) {
                *myReady = true;
                playSfx(SFX_MENU_SELECT);
            }
            if (down & KEY_B) {
                playSfx(SFX_MENU_MOVE);
                leaveNetToTitle();
                return;
            }
        } else if (down & KEY_B) {
            *myReady = false;
            playSfx(SFX_MENU_MOVE);
        }
        if (netIsHost()) {
            if (down & KEY_UP)   { g_game.startingStocks = (g_game.startingStocks >= 5) ? 1 : g_game.startingStocks + 1; playSfx(SFX_MENU_MOVE); }
            if (down & KEY_DOWN) { g_game.startingStocks = (g_game.startingStocks <= 1) ? 5 : g_game.startingStocks - 1; playSfx(SFX_MENU_MOVE); }
        }

        netSetLocalSelection(*myCursor, *myReady);
        *theirCursor = netRemoteLegend() % LEGEND_COUNT;
        *theirReady = netRemoteReady();

        if (netIsHost()) {
            u32 seed = (u32)g_game.matchTimer * 2654435761u ^ (u32)(held + 0x9E37u) ^ (u32)rand();
            netHostTryStart(g_game.startingStocks, seed);
        }
    }

    u32 seed; int stocks, hl, gl;
    if (netConsumeMatchStart(&seed, &stocks, &hl, &gl)) {
        startNetMatch(seed, stocks, hl, gl);
    }
}

// Ciclo di gioco in rete: campiona i tasti, invia, e simula solo quando ha gli
// input di entrambi i DS per il frame successivo.
static void updateNetMatch(u32 held, u32 down) {
    if (netGetPhase() == NETPH_FAILED) {
        g_game.state = STATE_NET_LOBBY;
        return;
    }

    // Abbandono: SELECT + START
    if ((held & KEY_SELECT) && (held & KEY_START)) {
        playSfx(SFX_MENU_MOVE);
        leaveNetToTitle();
        return;
    }

    g_netPendingPress |= (u16)(down & NET_KEY_MASK);
    u16 sample = (u16)(held & NET_KEY_MASK) | g_netPendingPress;
    sample &= ~(KEY_START | KEY_SELECT);       // niente pausa online
    if (netSubmitLocalKeys(sample)) g_netPendingPress = 0;

    if (g_game.state == STATE_GAMEOVER) {
        if ((down & KEY_A) || (down & KEY_START)) {
            playSfx(SFX_MENU_SELECT);
            g_game.p1Ready = g_game.p2Ready = false;
            netBackToChoose();               // torna alla selezione con lo stesso avversario
            g_game.state = STATE_NET_LOBBY;
        }
        return;
    }

    // Simula al massimo 2 frame per recuperare un piccolo ritardo
    for (int step = 0; step < 2; step++) {
        u16 k0, k1;
        if (!netGetFrameInputs(&k0, &k1)) break;
        netSimulateFrame(k0, k1);
        netAdvanceFrame();
        if (g_game.state == STATE_GAMEOVER) break;
    }
}

int main(void) {
    renderInitSystem();
    soundInitSystem();

    g_game.state = STATE_TITLE;
    g_game.mode = MODE_1P_CPU;
    g_game.difficulty = DIFF_MEDIUM;
    g_game.stage = STAGE_VALHOLM;
    g_game.startingStocks = 3;
    g_game.soundEnabled = true;
    g_game.menuCursor = 0;
    g_game.p1SelectCursor = 0;
    g_game.p2SelectCursor = 1;
    g_game.camX = 128.0f;
    g_game.camY = 104.0f;
    g_game.camZoom = 1.0f;

    int frameSeed = 0;

    while (1) {
        frameSeed++;
        scanKeys();
        u32 held = keysHeld();
        u32 down = keysDown();
        touchPosition touch;
        touchRead(&touch);

        updateSoundSystem();
        netPoll();

        switch (g_game.state) {
            case STATE_TITLE:
                if (down & KEY_UP) {
                    g_game.menuCursor = (g_game.menuCursor + 4) % 5;
                    playSfx(SFX_MENU_MOVE);
                }
                if (down & KEY_DOWN) {
                    g_game.menuCursor = (g_game.menuCursor + 1) % 5;
                    playSfx(SFX_MENU_MOVE);
                }
                if (down & KEY_TOUCH) {
                    // Voci alle righe 9,11,13,15,17 della console (8 pixel per riga)
                    int row = (touch.py / 8 - 8) / 2;
                    if (row >= 0 && row < 5) {
                        g_game.menuCursor = row;
                        down |= KEY_A;
                    }
                }
                if ((down & KEY_A) || (down & KEY_START)) {
                    srand(frameSeed);
                    playSfx(SFX_MENU_SELECT);
                    if (g_game.menuCursor == 4) {
                        g_game.soundEnabled = !g_game.soundEnabled;
                    } else if (g_game.menuCursor == 3) {
                        g_game.mode = MODE_NET;
                        g_game.menuCursor = 0;
                        g_game.p1Ready = g_game.p2Ready = false;
                        g_game.p1SelectCursor = 0;
                        g_game.p2SelectCursor = 1;
                        g_game.state = STATE_NET_LOBBY;
                        netStart();
                    } else {
                        g_game.mode = (GameMode)g_game.menuCursor;
                        g_game.menuCursor = 0;
                        if (g_game.mode == MODE_1P_CPU) {
                            g_game.state = STATE_MODE_SELECT;
                        } else {
                            g_game.p1Ready = false;
                            g_game.p2Ready = false;
                            g_game.state = STATE_CHAR_SELECT;
                        }
                    }
                }
                break;

            case STATE_MODE_SELECT:
                if (down & KEY_UP) {
                    g_game.menuCursor = (g_game.menuCursor + 2) % 3;
                    playSfx(SFX_MENU_MOVE);
                }
                if (down & KEY_DOWN) {
                    g_game.menuCursor = (g_game.menuCursor + 1) % 3;
                    playSfx(SFX_MENU_MOVE);
                }
                if (down & KEY_LEFT) {
                    if (g_game.menuCursor == 0)
                        g_game.difficulty = (CpuDifficulty)((g_game.difficulty + 2) % 3);
                    else if (g_game.menuCursor == 1)
                        g_game.startingStocks = (g_game.startingStocks == 1) ? 5 : ((g_game.startingStocks == 3) ? 1 : 3);
                    playSfx(SFX_MENU_MOVE);
                }
                if (down & KEY_RIGHT) {
                    if (g_game.menuCursor == 0)
                        g_game.difficulty = (CpuDifficulty)((g_game.difficulty + 1) % 3);
                    else if (g_game.menuCursor == 1)
                        g_game.startingStocks = (g_game.startingStocks == 1) ? 3 : ((g_game.startingStocks == 3) ? 5 : 1);
                    playSfx(SFX_MENU_MOVE);
                }
                if (down & KEY_B) {
                    g_game.state = STATE_TITLE;
                    g_game.menuCursor = 0;
                    playSfx(SFX_MENU_MOVE);
                }
                if ((down & KEY_A) || (down & KEY_START)) {
                    if (g_game.menuCursor == 2 || (down & KEY_START)) {
                        g_game.p1Ready = false;
                        g_game.p2Ready = false;
                        g_game.state = STATE_CHAR_SELECT;
                        playSfx(SFX_MENU_SELECT);
                    } else {
                        g_game.menuCursor = 2;
                        playSfx(SFX_MENU_MOVE);
                    }
                }
                break;

            case STATE_CHAR_SELECT:
                // START avvia immediatamente la partita su VALHOLM (mappa prestabilita)!
                if (down & KEY_START) {
                    g_game.p1Ready = true;
                    g_game.p2Ready = true;
                    g_game.fighters[0].legend = (LegendId)g_game.p1SelectCursor;
                    g_game.fighters[1].legend = (LegendId)g_game.p2SelectCursor;
                    g_game.stage = STAGE_VALHOLM;
                    playSfx(SFX_MENU_SELECT);
                    initMatch();
                    g_game.state = STATE_COUNTDOWN;
                    break;
                }
                if (!g_game.p1Ready) {
                    if (down & KEY_LEFT) {
                        g_game.p1SelectCursor = (g_game.p1SelectCursor + LEGEND_COUNT - 1) % LEGEND_COUNT;
                        playSfx(SFX_MENU_MOVE);
                    }
                    if (down & KEY_RIGHT) {
                        g_game.p1SelectCursor = (g_game.p1SelectCursor + 1) % LEGEND_COUNT;
                        playSfx(SFX_MENU_MOVE);
                    }
                    if (down & KEY_TOUCH) {
                        if (touch.px < 128)
                            g_game.p1SelectCursor = (g_game.p1SelectCursor + 1) % LEGEND_COUNT;
                        else
                            g_game.p2SelectCursor = (g_game.p2SelectCursor + 1) % LEGEND_COUNT;
                        playSfx(SFX_MENU_MOVE);
                    }
                    if (down & KEY_A) {
                        g_game.p1Ready = true;
                        playSfx(SFX_MENU_SELECT);
                    }
                    if (down & KEY_B) {
                        g_game.state = STATE_TITLE;
                        g_game.menuCursor = 0;
                        playSfx(SFX_MENU_MOVE);
                    }
                } else if (!g_game.p2Ready) {
                    if (down & KEY_LEFT) {
                        g_game.p2SelectCursor = (g_game.p2SelectCursor + LEGEND_COUNT - 1) % LEGEND_COUNT;
                        playSfx(SFX_MENU_MOVE);
                    }
                    if (down & KEY_RIGHT) {
                        g_game.p2SelectCursor = (g_game.p2SelectCursor + 1) % LEGEND_COUNT;
                        playSfx(SFX_MENU_MOVE);
                    }
                    if (down & KEY_A) {
                        g_game.p2Ready = true;
                        g_game.fighters[0].legend = (LegendId)g_game.p1SelectCursor;
                        g_game.fighters[1].legend = (LegendId)g_game.p2SelectCursor;
                        g_game.stage = STAGE_VALHOLM;
                        g_game.state = STATE_STAGE_SELECT;
                        playSfx(SFX_MENU_SELECT);
                    }
                    if (down & KEY_B) {
                        g_game.p1Ready = false;
                        playSfx(SFX_MENU_MOVE);
                    }
                }
                break;

            case STATE_STAGE_SELECT:
                if (down & KEY_UP) {
                    g_game.stage = (StageId)((g_game.stage + STAGE_COUNT - 1) % STAGE_COUNT);
                    playSfx(SFX_MENU_MOVE);
                }
                if (down & KEY_DOWN) {
                    g_game.stage = (StageId)((g_game.stage + 1) % STAGE_COUNT);
                    playSfx(SFX_MENU_MOVE);
                }
                if (down & KEY_B) {
                    g_game.p2Ready = false;
                    g_game.state = STATE_CHAR_SELECT;
                    playSfx(SFX_MENU_MOVE);
                }
                if ((down & KEY_A) || (down & KEY_START) || (down & KEY_TOUCH)) {
                    playSfx(SFX_MENU_SELECT);
                    initMatch();
                    g_game.state = STATE_COUNTDOWN;
                }
                break;

            case STATE_NET_LOBBY:
                updateNetLobby(down, held);
                break;

            case STATE_COUNTDOWN:
                if (g_game.mode == MODE_NET) { updateNetMatch(held, down); break; }
                if (g_game.countdownTimer % 50 == 0) {
                    playSfx(SFX_COUNTDOWN);
                }
                g_game.countdownTimer--;
                if (g_game.countdownTimer <= 0) {
                    playSfx(SFX_MENU_SELECT);
                    g_game.state = STATE_PLAYING;
                }
                break;

            case STATE_PLAYING:
                if (g_game.mode == MODE_NET) { updateNetMatch(held, down); break; }
                if (down & KEY_START) {
                    g_game.state = STATE_PAUSED;
                    g_game.menuCursor = 0;
                    playSfx(SFX_MENU_MOVE);
                    break;
                }
                if (g_game.mode == MODE_TRAINING && (down & KEY_SELECT)) {
                    g_game.fighters[0].damage = 0;
                    g_game.fighters[1].damage = 0;
                    g_game.pickup.active = true;
                    g_game.pickup.x = 128.0f;
                    g_game.pickup.y = 40.0f;
                    playSfx(SFX_PICKUP);
                }

                handleStandardInput(&g_game.fighters[0], held, down);
                if (g_game.mode == MODE_2P_LOCAL) {
                    handlePlayer2LocalInput(held, down, touch);
                }
                updateMatchPhysics();
                break;

            case STATE_PAUSED:
                if (down & KEY_UP) {
                    g_game.menuCursor = (g_game.menuCursor + 2) % 3;
                    playSfx(SFX_MENU_MOVE);
                }
                if (down & KEY_DOWN) {
                    g_game.menuCursor = (g_game.menuCursor + 1) % 3;
                    playSfx(SFX_MENU_MOVE);
                }
                if (down & KEY_START) {
                    g_game.state = STATE_PLAYING;
                    playSfx(SFX_MENU_SELECT);
                }
                if (down & KEY_A) {
                    playSfx(SFX_MENU_SELECT);
                    if (g_game.menuCursor == 0) {
                        g_game.state = STATE_PLAYING;
                    } else if (g_game.menuCursor == 1) {
                        initMatch();
                        g_game.state = STATE_COUNTDOWN;
                    } else {
                        g_game.state = STATE_TITLE;
                        g_game.menuCursor = 0;
                    }
                }
                break;

            case STATE_GAMEOVER:
                if (g_game.mode == MODE_NET) { updateNetMatch(held, down); break; }
                if ((down & KEY_UP) || (down & KEY_DOWN)) {
                    g_game.menuCursor = 1 - g_game.menuCursor;
                    playSfx(SFX_MENU_MOVE);
                }
                if ((down & KEY_A) || (down & KEY_START)) {
                    playSfx(SFX_MENU_SELECT);
                    if (g_game.menuCursor == 0) {
                        initMatch();
                        g_game.state = STATE_COUNTDOWN;
                    } else {
                        g_game.state = STATE_TITLE;
                        g_game.menuCursor = 0;
                    }
                }
                break;
        }

        renderFrame();
        swiWaitForVBlank();
        renderPresentBottom();
    }

    return 0;
}
