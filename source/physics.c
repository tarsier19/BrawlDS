#include "physics.h"
#include "sound.h"
#include <stdlib.h>
#include <math.h>

const LegendInfo LEGENDS[LEGEND_COUNT] = {
    {
        "HALVARD", "Il Vichingo", "Spada & Martello",
        6, 6, 5, 5,
        RGB15(8, 22, 10),   // Verde foresta
        RGB15(26, 20, 8),   // Oro vichingo
        RGB15(14, 31, 10),  // Aura verde smeraldo
        RGB15(24, 26, 28)   // Acciaio
    },
    {
        "ASTERION", "Cavaliere Stellare", "Lancia Cosmica",
        5, 6, 6, 6,
        RGB15(28, 22, 4),   // Armatura oro
        RGB15(4, 16, 31),   // Visiera/dettagli blu
        RGB15(6, 26, 31),   // Aura ciano cosmica
        RGB15(10, 28, 31)   // Lancia energetica
    },
    {
        "VESPER", "Mietitrice", "Falce Spettrale",
        7, 5, 4, 7,
        RGB15(12, 6, 20),   // Mantello viola scuro
        RGB15(24, 10, 28),  // Sciarpa ametista
        RGB15(28, 8, 31),   // Aura viola spettrale
        RGB15(22, 12, 30)   // Falce
    },
    {
        "SKOLL", "Lupo Artico", "Artigli Glaciali",
        7, 4, 6, 6,
        RGB15(26, 28, 31),  // Pelliccia bianca
        RGB15(8, 18, 28),   // Dettagli blu ghiaccio
        RGB15(14, 28, 31),  // Aura ghiaccio
        RGB15(16, 30, 31)   // Guanti glaciali
    }
};

const StageInfo STAGES[STAGE_COUNT] = {
    {
        "VALHOLM", "Isola Celeste del Valhalla",
        RGB15(6, 17, 29), RGB15(22, 28, 31),
        2,
        {
            { 34.0f, 142.0f, 188.0f, 24.0f, false, RGB15(10, 26, 11), RGB15(14, 16, 21) },
            { 92.0f,  98.0f,  72.0f,  8.0f, true,  RGB15(28, 29, 31), RGB15(20, 22, 26) }
        }
    },
    {
        "FANGWILD", "Foresta Antica Incantata",
        RGB15(2, 10, 10), RGB15(8, 18, 14),
        3,
        {
            { 44.0f, 144.0f, 168.0f, 22.0f, false, RGB15(6, 26, 16),  RGB15(10, 12, 14) },
            { 40.0f, 102.0f,  56.0f,  7.0f, true,  RGB15(12, 28, 22), RGB15(8, 18, 14) },
            { 160.0f,102.0f,  56.0f,  7.0f, true,  RGB15(12, 28, 22), RGB15(8, 18, 14) }
        }
    },
    {
        "TWILIGHT GROVE", "Rovine Lunari Sospese",
        RGB15(2, 3, 12), RGB15(8, 6, 18),
        3,
        {
            { 28.0f, 144.0f,  86.0f, 22.0f, false, RGB15(12, 16, 26), RGB15(8, 10, 16) },
            { 138.0f,126.0f,  90.0f, 22.0f, false, RGB15(12, 16, 26), RGB15(8, 10, 16) },
            { 86.0f,  86.0f,  72.0f,  7.0f, true,  RGB15(20, 22, 31), RGB15(12, 14, 22) }
        }
    }
};

static bool checkOverlap(float ax, float ay, float aw, float ah, float bx, float by, float bw, float bh) {
    return (ax < bx + bw && ax + aw > bx && ay < by + bh && ay + ah > by);
}

void spawnParticles(float x, float y, int count, u16 color, float speedScale) {
    int spawned = 0;
    for (int i = 0; i < MAX_PARTICLES && spawned < count; i++) {
        if (!g_game.particles[i].active) {
            Particle *p = &g_game.particles[i];
            p->active = true;
            p->x = x;
            p->y = y;
            float angle = ((rand() % 360) * 3.14159f) / 180.0f;
            float spd = ((rand() % 100) / 100.0f + 0.35f) * speedScale;
            p->vx = cosf(angle) * spd;
            p->vy = sinf(angle) * spd;
            p->size = (float)(2 + (rand() % 3));
            p->maxLife = 12 + (rand() % 14);
            p->life = p->maxLife;
            p->color = color;
            spawned++;
        }
    }
}

void triggerScreenShake(int frames, float magnitude) {
    if (frames > g_game.screenShakeTimer) {
        g_game.screenShakeTimer = frames;
    }
    if (magnitude > g_game.screenShakeMag) {
        g_game.screenShakeMag = magnitude;
    }
}

void resetFighter(Fighter *f, float spawnX, float spawnY) {
    f->x = spawnX;
    f->y = spawnY;
    f->prevX = spawnX;
    f->prevY = spawnY;
    f->vx = 0.0f;
    f->vy = 0.0f;
    f->w = FIGHTER_W;
    f->h = FIGHTER_H;
    f->jumpsLeft = MAX_JUMPS;
    f->onGround = false;
    f->onWall = false;
    f->wallDir = 0;
    f->onLedge = false;
    f->ledgePlatformIdx = 0;
    f->ledgeDir = 0;
    f->ledgeTimer = 0;
    f->ledgeCooldown = 0;
    f->dropThroughTimer = 0;
    f->damage = 0;
    f->hasWeapon = false;
    f->currentAttack = ATK_NONE;
    f->attackTimer = 0;
    f->attackTotalFrames = 0;
    f->attackHasHit = false;
    f->gcRingTimer = 0;
    f->recoveryUsed = false;
    f->bufferType = BUF_NONE;
    f->bufferTimer = 0;
    f->dodgeTimer = 0;
    f->dodgeCooldown = 0;
    f->hitstunTimer = 0;
    f->invulnSpawnTimer = 90;
    f->animTimer = 0.0f;
}

void initMatch(void) {
    g_game.countdownTimer = 150;
    g_game.matchTimer = 0;
    g_game.hitstopTimer = 0;
    g_game.screenShakeTimer = 0;
    g_game.screenShakeMag = 0.0f;
    g_game.weaponSpawnTimer = 150;
    g_game.winnerId = -1;

    g_game.camX = 128.0f;
    g_game.camY = 104.0f;
    g_game.camZoom = 1.0f;

    g_game.pickup.active = false;
    g_game.koBeam.active = false;

    for (int i = 0; i < MAX_THROWN; i++) g_game.thrown[i].active = false;
    for (int i = 0; i < MAX_PARTICLES; i++) g_game.particles[i].active = false;

    int stocks = (g_game.mode == MODE_TRAINING) ? 99 : g_game.startingStocks;

    for (int i = 0; i < 2; i++) {
        Fighter *f = &g_game.fighters[i];
        f->id = i;
        f->isCpu = (i == 1 && g_game.mode != MODE_2P_LOCAL && g_game.mode != MODE_NET);
        f->stocks = stocks;
        f->kos = 0;
        f->totalDamageDealt = 0;
        f->facing = (i == 0) ? 1 : -1;
        float sx = (i == 0) ? 72.0f : 170.0f;
        resetFighter(f, sx, 34.0f);
    }
}

void releaseLedge(Fighter *f, bool climbOntoStage) {
    if (!f->onLedge) return;
    const StageInfo *st = &STAGES[g_game.stage];
    int idx = f->ledgePlatformIdx;
    if (idx < 0 || idx >= st->platformCount) idx = 0;
    const Platform *p = &st->platforms[idx];

    f->onLedge = false;
    f->ledgeCooldown = 16;

    if (climbOntoStage) {
        f->y = p->y - f->h;
        if (f->ledgeDir == 1) {
            f->x = p->x + 3.0f;
        } else {
            f->x = p->x + p->w - f->w - 3.0f;
        }
        f->vx = 0.0f;
        f->vy = 0.0f;
        f->onGround = true;
        f->jumpsLeft = MAX_JUMPS;
        spawnParticles(f->x + f->w * 0.5f, f->y + f->h, 4, RGB15(28, 28, 28), 1.2f);
    } else {
        f->vy = 0.8f;
    }
}

void performJump(Fighter *f) {
    if (f->hitstunTimer > 0 || f->dodgeTimer > 0 || f->attackTimer > 0) return;

    const LegendInfo *leg = &LEGENDS[f->legend];
    float moveSpd = 2.05f + (leg->spd * 0.12f);
    float jumpForce = -5.65f;

    if (f->onLedge) {
        // Ledge Jump: salto rapido verso l'alto e leggermente verso l'arena
        int dir = f->ledgeDir;
        f->onLedge = false;
        f->ledgeCooldown = 14;
        f->vy = jumpForce * 1.03f;
        f->vx = dir * (moveSpd * 0.7f);
        f->facing = dir;
        if (f->jumpsLeft > 0) f->jumpsLeft--;
        playSfx(SFX_JUMP);
        spawnParticles(f->x + f->w * 0.5f, f->y + f->h * 0.5f, 6, RGB15(30, 30, 30), 1.6f);
    } else if (f->onWall && !f->onGround) {
        // Wall Jump
        f->vy = jumpForce;
        f->vx = -f->wallDir * (moveSpd * 1.32f);
        f->facing = -f->wallDir;
        f->onWall = false;
        playSfx(SFX_JUMP);
        spawnParticles(f->x + f->w * 0.5f, f->y + f->h * 0.5f, 6, RGB15(30, 30, 30), 1.8f);
    } else if (f->jumpsLeft > 0) {
        f->vy = jumpForce;
        f->jumpsLeft--;
        f->onGround = false;
        playSfx(SFX_JUMP);
        spawnParticles(f->x + f->w * 0.5f, f->y + f->h, 5, RGB15(28, 28, 28), 1.5f);
    }
}

// ---------------------------------------------------------------------------
// Tabella delle 24 mosse. Coordinate pensate per un personaggio 12x18 che guarda
// a destra: hx e' relativo al centro del corpo, hy alla sommita' della testa.
// ---------------------------------------------------------------------------
//  name               st ac rc   hx   hy  hw  hh  dmg dW   kb   ang  flags                     vx     vy    cx cy  rad th  arcS arcE   wS   wE
const MoveDef MOVES[ATK_MOVE_COUNT] = {
    // ===== LEGGERI A TERRA =====
    { "Jab",               4, 3, 7,   2,   3, 17, 10,  7, 10, 2.0f,  30, MV_SET_VX,                 0.6f,  0.0f,  4,-1, 17, 6,  -40,  25,   20, 110 },
    { "Affondo",           5, 4, 9,   0,   4, 22, 11,  8, 12, 2.5f,  25, MV_SET_VX,                 2.8f,  0.0f,  2, 0, 20, 7,  -55,  35,    0, 120 },
    { "Fendente Alto",     5, 4,10, -11, -12, 22, 16,  8, 11, 2.6f,  86, 0,                         0.0f,  0.0f,  0,-4, 17, 6,  200, 340,  -70,  70 },
    { "Spazzata",          4, 4, 9,   0,  11, 20,  8,  7, 10, 2.8f,  75, MV_SET_VX,                 1.0f,  0.0f,  4, 5, 16, 5,   70,   0,  160,  95 },
    { "Montante",          5, 4,10,   2,  -8, 18, 16,  8, 11, 2.7f,  55, MV_SET_VX,                 0.8f,  0.0f,  2,-3, 19, 6,   30, -75,  135,  10 },
    { "Scivolata",         5, 5,11,   0,  10, 22,  8,  8, 11, 2.6f,  18, MV_SET_VX,                 3.2f,  0.0f,  3, 6, 18, 5,  -10,  60,   80, 150 },
    // ===== LEGGERI IN ARIA =====
    { "Arco Aereo",        5, 5, 9, -12,  -8, 24, 20,  8, 11, 2.6f,  70, 0,                         0.0f,  0.0f,  0,-1, 18, 7,  200, 350,  -60, 100 },
    { "Taglio Aereo",      5, 4,10,   0,   2, 21, 12,  9, 13, 3.1f,  30, MV_SET_VX,                 2.4f,  0.0f,  2, 0, 20, 7,  -50,  40,   10, 125 },
    { "Ruota Celeste",     4, 4, 9, -10, -14, 20, 14,  8, 11, 2.8f,  88, 0,                         0.0f,  0.0f,  0,-3, 18, 6,  190, 350,  -80,  80 },
    { "Picchiata",         6, 5,10,  -8,  12, 16, 14,  9, 12, 3.0f, -65, MV_MIN_VY,                 0.0f,  1.2f,  0, 6, 17, 6,   20, 160,  120, 220 },
    { "Ala Ascendente",    5, 4,10,   2, -10, 18, 16,  8, 11, 2.9f,  50, 0,                         0.0f,  0.0f,  2,-2, 19, 6,   30, -80,  130,  15 },
    { "Calcio Tuffo",      6, 6,10,   0,   8, 18, 14,  9, 12, 2.8f, -30, MV_SET_VX | MV_SET_VY,     2.6f,  3.0f,  2, 4, 18, 6,  -40,  70,   60, 160 },
    // ===== PESANTI (SIGNATURE) A TERRA =====
    { "Colpo Tonante",     9, 6,14,  -2, -10, 22, 24, 16, 21, 4.0f,  65, MV_DAMP_VX,                0.0f,  0.0f,  2,-2, 23, 9, -120,  30,  -40, 150 },
    { "Carica Furiosa",    9, 7,14,   0,   0, 26, 16, 17, 23, 4.3f,  28, MV_SET_VX,                 4.4f,  0.0f,  2, 0, 25,10,  -65,  50,  -20, 130 },
    { "Pilastro",          8, 8,14, -12, -16, 24, 26, 15, 20, 4.0f,  82, MV_SET_VY | MV_DAMP_VX | MV_RECOVERY, 0.0f, -4.2f, 0,-4, 24, 9, 200, 340, -90, 90 },
    { "Terremoto",        10, 6,16, -20,   8, 40, 12, 15, 20, 3.9f,  48, MV_DAMP_VX,                0.0f,  0.0f,  0, 7, 24, 8,    5, 175,   90, 180 },
    { "Slancio Lunare",    9, 7,14,   0, -12, 22, 24, 16, 21, 4.1f,  55, MV_SET_VX | MV_SET_VY | MV_RECOVERY, 2.5f, -3.0f, 2,-3, 23, 9, 40, -90, 150, 0 },
    { "Falciata Bassa",   10, 6,15,  -2,   8, 30, 11, 16, 21, 3.8f,  20, MV_SET_VX,                 1.5f,  0.0f,  2, 6, 24, 8,  -20,  70,   60, 170 },
    // ===== PESANTI (SIGNATURE) IN ARIA =====
    { "Vortice",           8, 8,14, -16, -10, 32, 30, 15, 20, 3.8f,  60, MV_SET_VY,                 0.0f, -1.0f,  0, 0, 22, 9,  -90, 250, -180, 180 },
    { "Cometa",            9, 7,14,   0,   0, 26, 16, 16, 22, 4.2f,  28, MV_SET_VX | MV_SET_VY,     4.2f, -0.6f,  2, 0, 25,10,  -60,  50,  -20, 130 },
    { "Fenice",            7, 9,14, -12, -16, 24, 26, 14, 19, 3.9f,  84, MV_SET_VY | MV_DAMP_VX | MV_RECOVERY, 0.0f, -4.2f, 0,-4, 22, 9, 200, 340, -100, 100 },
    { "Meteora",           8,10,16, -12,   6, 24, 18, 15, 20, 3.8f, -65, MV_SET_VY | MV_DAMP_VX,    0.0f,  4.6f,  0, 6, 22, 8,    5, 175,  120, 200 },
    { "Ascesa Stellare",   8, 8,14,  -2, -12, 22, 24, 15, 20, 4.0f,  55, MV_SET_VX | MV_SET_VY | MV_RECOVERY, 3.0f, -3.6f, 2,-3, 23, 9, 40, -90, 150, 0 },
    { "Stella Cadente",    8, 9,15,   0,   4, 22, 18, 15, 20, 3.8f, -40, MV_SET_VX | MV_SET_VY,     3.2f,  4.0f,  2, 5, 23, 9,  -50,  80,   50, 170 },
};

static DirClass classifyDirection(bool up, bool down, bool side) {
    if (up && side)   return DIRC_UPSIDE;
    if (down && side) return DIRC_DOWNSIDE;
    if (up)           return DIRC_UP;
    if (down)         return DIRC_DOWN;
    if (side)         return DIRC_SIDE;
    return DIRC_NEUTRAL;
}

static int moveTotalFrames(const Fighter *f, const MoveDef *m) {
    int dexBonus = LEGENDS[f->legend].dex - 5;           // -4..+5
    int total = m->startup + m->active + m->recovery - dexBonus / 2;
    if (total < m->startup + m->active + 3) total = m->startup + m->active + 3;
    return total;
}

void startAttack(Fighter *f, bool isHeavy, bool upHeld, bool downHeld, bool leftHeld, bool rightHeld) {
    if (f->hitstunTimer > 0) return;
    if (f->attackTimer > 0) return;
    if (f->dodgeTimer > 0 && f->onGround) return;

    // Se appeso al bordo, risale ed esegue l'attacco subito sul bordo
    if (f->onLedge) {
        releaseLedge(f, true);
    }

    if (leftHeld && !rightHeld)      f->facing = -1;
    else if (rightHeld && !leftHeld) f->facing = 1;
    bool sideHeld = (leftHeld != rightHeld);

    bool inAir = !f->onGround;
    DirClass dc = classifyDirection(upHeld && !downHeld, downHeld && !upHeld, sideHeld);
    AttackType type = ATK_MAKE(isHeavy, inAir, dc);
    const MoveDef *m = &MOVES[type - 1];
    const LegendInfo *leg = &LEGENDS[f->legend];

    // Gravity Cancel: pesante in aria durante una schivata
    if (isHeavy && inAir && f->dodgeTimer > 0) {
        f->dodgeTimer = 0;
        f->gcRingTimer = 18;
    }

    // Movimento della mossa
    bool allowVertical = true;
    if (m->moveFlags & MV_RECOVERY) {
        if (f->recoveryUsed && inAir) allowVertical = false;   // un solo recupero per salto
        f->recoveryUsed = true;
    }
    if (m->moveFlags & MV_DAMP_VX) f->vx *= 0.4f;
    if (m->moveFlags & MV_SET_VX)  f->vx = f->facing * m->vxParam;
    if ((m->moveFlags & MV_SET_VY) && allowVertical) {
        // a terra le mosse "in basso" non devono spingere sotto il pavimento
        if (!(f->onGround && m->vyParam > 0.0f)) f->vy = m->vyParam;
    }
    if ((m->moveFlags & MV_MIN_VY) && f->vy < m->vyParam) f->vy = m->vyParam;
    if (f->vy < -0.1f) f->onGround = false;

    if (isHeavy) {
        playSfx(SFX_SIG_ATK);
        spawnParticles(f->x + f->w * 0.5f, f->y + f->h * 0.5f, 9, leg->sigColor, 2.2f);
    } else {
        playSfx(SFX_LIGHT_ATK);
    }

    int duration = moveTotalFrames(f, m);
    f->currentAttack = type;
    f->attackTimer = duration;
    f->attackTotalFrames = duration;
    f->attackHasHit = false;
    f->invulnSpawnTimer = 0;
}

void performDodge(Fighter *f, int dirX, int dirY) {
    if (f->dodgeTimer > 0 || f->dodgeCooldown > 0 || f->hitstunTimer > 0) return;

    if (f->onLedge) {
        f->onLedge = false;
        f->ledgeCooldown = 16;
        if (dirX == 0 && dirY == 0) dirX = f->ledgeDir;
    }

    f->dodgeTimer = 15;
    f->dodgeCooldown = 44;
    f->attackTimer = 0;
    f->currentAttack = ATK_NONE;
    f->invulnSpawnTimer = 0;

    float dodgeSpd = 4.7f;
    if (dirX != 0 || dirY != 0) {
        float len = sqrtf((float)(dirX * dirX + dirY * dirY));
        f->vx = (dirX / len) * dodgeSpd;
        f->vy = (dirY / len) * dodgeSpd * 0.85f;
    } else {
        f->vx *= 0.2f;
        f->vy *= 0.2f;
    }

    playSfx(SFX_DODGE);
    spawnParticles(f->x + f->w * 0.5f, f->y + f->h * 0.5f, 6, RGB15(28, 30, 31), 1.6f);
}

void handleWeaponAction(Fighter *f) {
    if (f->hitstunTimer > 0) return;

    // 1. Se non ha un'arma e c'e' una spada luminosa vicina, la raccoglie
    if (!f->hasWeapon && g_game.pickup.active) {
        if (checkOverlap(f->x - 10, f->y - 10, f->w + 20, f->h + 20,
                         g_game.pickup.x - 10, g_game.pickup.y - 10, 20, 20)) {
            f->hasWeapon = true;
            g_game.pickup.active = false;
            playSfx(SFX_PICKUP);
            spawnParticles(f->x + f->w * 0.5f, f->y + f->h * 0.5f, 12, LEGENDS[f->legend].sigColor, 2.4f);
            return;
        }
    }

    // 2. Se ha gia' un'arma, la lancia come proiettile!
    if (f->hasWeapon) {
        if (f->onLedge) releaseLedge(f, false);
        for (int i = 0; i < MAX_THROWN; i++) {
            if (!g_game.thrown[i].active) {
                ThrownWeapon *tw = &g_game.thrown[i];
                tw->active = true;
                tw->ownerId = f->id;
                tw->legend = f->legend;
                tw->x = f->x + f->w * 0.5f;
                tw->y = f->y + f->h * 0.4f;
                tw->vx = f->facing * 6.0f;
                tw->vy = -1.1f;
                tw->angle = 0.0f;
                tw->life = 75;
                f->hasWeapon = false;
                playSfx(SFX_THROW);
                break;
            }
        }
    }
}

void queueFighterAction(Fighter *f, BufferedAction act, bool up, bool down, bool left, bool right) {
    bool canActNow = (f->hitstunTimer == 0 && f->attackTimer == 0 &&
                      (f->dodgeTimer == 0 || (act == BUF_HEAVY && !f->onGround)));
    if (canActNow) {
        if (act == BUF_LIGHT)  startAttack(f, false, up, down, left, right);
        if (act == BUF_HEAVY)  startAttack(f, true,  up, down, left, right);
        if (act == BUF_JUMP)   performJump(f);
        if (act == BUF_WEAPON) handleWeaponAction(f);
        if (act == BUF_DODGE) {
            int dx = right ? 1 : (left ? -1 : 0);
            int dy = down ? 1 : (up ? -1 : 0);
            performDodge(f, dx, dy);
        }
    } else if (f->hitstunTimer <= 6) {
        // Buffer di 6 frame per eseguire l'azione al primo frame utile!
        f->bufferType = act;
        f->bufferTimer = 6;
        f->bufUp = up;
        f->bufDown = down;
        f->bufLeft = left;
        f->bufRight = right;
    }
}

static void applyHit(Fighter *attacker, Fighter *defender, int baseDamage, float baseKnockback, float angleDeg, bool isHeavy) {
    const LegendInfo *atkLeg = &LEGENDS[attacker->legend];
    const LegendInfo *defLeg = &LEGENDS[defender->legend];

    float atkMult = 0.85f + (atkLeg->atk * 0.035f);
    float defMult = 1.15f - (defLeg->def * 0.03f);
    int finalDmg = (int)(baseDamage * atkMult * defMult);
    if (finalDmg < 4) finalDmg = 4;

    defender->damage += finalDmg;
    if (defender->damage > 999) defender->damage = 999;
    attacker->totalDamageDealt += finalDmg;

    float dmgFactor = (defender->damage / 18.0f) + ((defender->damage * defender->damage) / 4800.0f);
    float totalKb = (baseKnockback + dmgFactor * (isHeavy ? 1.38f : 0.96f)) * defMult;

    float rad = angleDeg * 3.14159f / 180.0f;
    defender->vx = attacker->facing * cosf(rad) * totalKb;
    defender->vy = -sinf(rad) * totalKb;

    defender->hitstunTimer = isHeavy ? 18 : 11;
    defender->attackTimer = 0;
    defender->currentAttack = ATK_NONE;
    defender->onLedge = false;
    defender->recoveryUsed = false;

    if (isHeavy || defender->damage >= 110) {
        g_game.hitstopTimer = 5;
        triggerScreenShake(10, 4.5f);
        playSfx(SFX_HIT_HEAVY);
        spawnParticles(defender->x + defender->w * 0.5f, defender->y + defender->h * 0.5f, 16, atkLeg->sigColor, 3.8f);
    } else {
        g_game.hitstopTimer = 2;
        triggerScreenShake(4, 2.0f);
        playSfx(SFX_HIT_LIGHT);
        spawnParticles(defender->x + defender->w * 0.5f, defender->y + defender->h * 0.5f, 8, RGB15(31, 28, 12), 2.5f);
    }
}

static void checkFighterAttacks(Fighter *attacker, Fighter *defender) {
    if (attacker->attackTimer <= 0 || attacker->attackHasHit) return;
    if (attacker->currentAttack <= ATK_NONE || attacker->currentAttack > ATK_MOVE_COUNT) return;
    if (defender->dodgeTimer > 0 || defender->invulnSpawnTimer > 0) return;
    // Breve invulnerabilita' nei primi 16 frame dopo aver afferrato il bordo
    if (defender->onLedge && defender->ledgeTimer < 16) return;

    const MoveDef *m = &MOVES[attacker->currentAttack - 1];
    int elapsed = attacker->attackTotalFrames - attacker->attackTimer;
    if (elapsed < m->startup || elapsed >= m->startup + m->active) return;

    // L'arma allunga la portata in avanti (o su entrambi i lati per le mosse centrate)
    float reach = attacker->hasWeapon ? 5.0f : 0.0f;
    float hxRel = m->hx, hw = m->hw;
    if (reach > 0.0f) {
        if (hxRel < 0.0f) { hxRel -= reach * 0.5f; hw += reach; }
        else              { hw += reach; }
    }

    float cx = attacker->x + attacker->w * 0.5f;
    float hx = (attacker->facing == 1) ? (cx + hxRel) : (cx - hxRel - hw);
    float hy = attacker->y + m->hy;

    if (checkOverlap(hx, hy, hw, (float)m->hh, defender->x, defender->y, defender->w, defender->h)) {
        int dmg = attacker->hasWeapon ? m->dmgWeapon : m->dmg;
        float angle = (float)m->angle;
        // Gli spike verso il basso a terra diventano lanci normali (il bersaglio e' sul pavimento)
        if (angle < 0.0f && defender->onGround) angle = 40.0f;
        attacker->attackHasHit = true;
        applyHit(attacker, defender, dmg, m->kb, angle, ATK_IS_HEAVY(attacker->currentAttack));
    }
}

static void updateSingleFighter(Fighter *f) {
    const StageInfo *st = &STAGES[g_game.stage];
    const LegendInfo *leg = &LEGENDS[f->legend];

    f->prevX = f->x;
    f->prevY = f->y;

    if (f->attackTimer > 0) {
        f->attackTimer--;
        if (f->attackTimer == 0) f->currentAttack = ATK_NONE;
    }
    if (f->dodgeTimer > 0) f->dodgeTimer--;
    if (f->dodgeCooldown > 0) f->dodgeCooldown--;
    if (f->hitstunTimer > 0) f->hitstunTimer--;
    if (f->invulnSpawnTimer > 0) f->invulnSpawnTimer--;
    if (f->dropThroughTimer > 0) f->dropThroughTimer--;
    if (f->ledgeCooldown > 0) f->ledgeCooldown--;
    if (f->gcRingTimer > 0) f->gcRingTimer--;

    // Esecuzione Input Buffer appena il personaggio torna libero
    if (f->bufferTimer > 0) {
        f->bufferTimer--;
        if (f->hitstunTimer == 0 && f->attackTimer == 0 && f->dodgeTimer == 0) {
            BufferedAction act = f->bufferType;
            f->bufferType = BUF_NONE;
            f->bufferTimer = 0;
            queueFighterAction(f, act, f->bufUp, f->bufDown, f->bufLeft, f->bufRight);
        }
    }

    // Stato appeso al bordo della mappa (Ledge Hang)
    if (f->onLedge) {
        int idx = f->ledgePlatformIdx;
        if (idx < 0 || idx >= st->platformCount) idx = 0;
        const Platform *p = &st->platforms[idx];

        f->vx = 0.0f;
        f->vy = 0.0f;
        f->onGround = false;
        f->onWall = false;
        f->facing = f->ledgeDir;
        f->x = (f->ledgeDir == 1) ? (p->x - f->w + 1.0f) : (p->x + p->w - 1.0f);
        f->y = p->y + 1.0f;
        f->ledgeTimer++;

        // Dopo 3 secondi (180 frame) appeso al bordo si stacca automaticamente
        if (f->ledgeTimer > 180) {
            releaseLedge(f, false);
        }
        return;
    }

    // Gravita'
    float gravity = 0.27f;
    if (f->dodgeTimer > 0) {
        f->vy *= 0.86f;
    } else if (f->onWall && f->vy > 0) {
        f->vy += gravity * 0.35f;
        if (f->vy > 1.35f) f->vy = 1.35f;
    } else {
        f->vy += gravity;
        if (f->vy > 6.5f) f->vy = 6.5f;
    }

    // Attrito orizzontale
    if (f->hitstunTimer == 0 && f->dodgeTimer == 0) {
        f->vx *= f->onGround ? 0.78f : 0.86f;
    } else {
        f->vx *= 0.94f;
    }

    if (fabsf(f->vx) > 0.3f && f->onGround) {
        f->animTimer += 0.38f;
    } else {
        f->animTimer = 0.0f;
    }

    float oldX = f->x;
    float oldY = f->y;

    f->x += f->vx;
    f->y += f->vy;

    f->onGround = false;
    f->onWall = false;
    f->wallDir = 0;

    // Collisioni piattaforme + Aggrappo ai Bordi (Ledge Grab)
    for (int i = 0; i < st->platformCount; i++) {
        const Platform *p = &st->platforms[i];

        // 1. Atterraggio dall'alto
        if (f->vy >= 0.0f && f->x + f->w > p->x && f->x < p->x + p->w) {
            if (!(p->isSoft && f->dropThroughTimer > 0)) {
                if (oldY + f->h <= p->y + 4.5f && f->y + f->h >= p->y) {
                    f->y = p->y - f->h;
                    f->vy = 0.0f;
                    f->onGround = true;
                    f->jumpsLeft = MAX_JUMPS;
                    f->recoveryUsed = false;
                }
            }
        }

        // 2. Aggrappo ai Bordi (Ledge Grab) sulle piattaforme solide!
        if (!p->isSoft && !f->onGround && f->hitstunTimer == 0 && f->dodgeTimer == 0 &&
            f->ledgeCooldown == 0 && f->dropThroughTimer == 0 && f->vy >= -1.8f) {
            // Bordo sinistro (p->x)
            if (f->x + f->w >= p->x - 6.0f && f->x + f->w <= p->x + 6.0f &&
                f->y >= p->y - 8.0f && f->y <= p->y + 13.0f) {
                f->onLedge = true;
                f->ledgePlatformIdx = i;
                f->ledgeDir = 1;
                f->facing = 1;
                f->x = p->x - f->w + 1.0f;
                f->y = p->y + 1.0f;
                f->vx = 0.0f;
                f->vy = 0.0f;
                f->jumpsLeft = MAX_JUMPS;
                f->dodgeCooldown = 0;
                f->ledgeTimer = 0;
                f->recoveryUsed = false;
                playSfx(SFX_LEDGE_GRAB);
                spawnParticles(p->x, p->y + 2.0f, 5, RGB15(28, 30, 31), 1.2f);
                break;
            }
            // Bordo destro (p->x + p->w)
            if (f->x >= p->x + p->w - 6.0f && f->x <= p->x + p->w + 6.0f &&
                f->y >= p->y - 8.0f && f->y <= p->y + 13.0f) {
                f->onLedge = true;
                f->ledgePlatformIdx = i;
                f->ledgeDir = -1;
                f->facing = -1;
                f->x = p->x + p->w - 1.0f;
                f->y = p->y + 1.0f;
                f->vx = 0.0f;
                f->vy = 0.0f;
                f->jumpsLeft = MAX_JUMPS;
                f->dodgeCooldown = 0;
                f->ledgeTimer = 0;
                f->recoveryUsed = false;
                playSfx(SFX_LEDGE_GRAB);
                spawnParticles(p->x + p->w, p->y + 2.0f, 5, RGB15(28, 30, 31), 1.2f);
                break;
            }
        }

        // 3. Muri laterali (solo piattaforme solide)
        if (!p->isSoft && !f->onLedge && f->y + f->h > p->y + 4.0f && f->y < p->y + p->h - 2.0f) {
            if (oldX + f->w <= p->x + 2.0f && f->x + f->w >= p->x) {
                f->x = p->x - f->w;
                f->vx = 0.0f;
                f->onWall = true;
                f->wallDir = 1;
                f->jumpsLeft = MAX_JUMPS;
            }
            if (oldX >= p->x + p->w - 2.0f && f->x <= p->x + p->w) {
                f->x = p->x + p->w;
                f->vx = 0.0f;
                f->onWall = true;
                f->wallDir = -1;
                f->jumpsLeft = MAX_JUMPS;
            }
        }
    }

    // Controllo KO (Blast Zones)
    bool outLeft   = (f->x < BLAST_LEFT);
    bool outRight  = (f->x > BLAST_RIGHT);
    bool outBottom = (f->y > BLAST_BOTTOM);
    bool outTop    = (f->y < BLAST_TOP && f->hitstunTimer > 0);

    if (outLeft || outRight || outBottom || outTop) {
        playSfx(SFX_KO);
        triggerScreenShake(16, 6.0f);

        g_game.koBeam.active = true;
        g_game.koBeam.x = outLeft ? 0.0f : (outRight ? 256.0f : f->x);
        g_game.koBeam.y = outTop ? 0.0f : (outBottom ? 192.0f : f->y);
        g_game.koBeam.timer = 22;
        g_game.koBeam.color = leg->sigColor;
        spawnParticles(g_game.koBeam.x, g_game.koBeam.y, 26, leg->sigColor, 4.5f);

        int otherIdx = 1 - f->id;
        g_game.fighters[otherIdx].kos++;

        if (g_game.mode != MODE_TRAINING) {
            f->stocks--;
        }

        if (f->stocks <= 0) {
            g_game.winnerId = otherIdx;
            g_game.state = STATE_GAMEOVER;
            g_game.menuCursor = 0;
        } else {
            resetFighter(f, 121.0f, 24.0f);
        }
    }
}

static void updateCpuAi(Fighter *cpu, Fighter *target) {
    if (cpu->hitstunTimer > 0) return;

    const LegendInfo *leg = &LEGENDS[cpu->legend];
    float moveSpd = 1.95f + (leg->spd * 0.11f);

    // 0. Se appeso al bordo, risali o attacca dopo un attimo
    if (cpu->onLedge) {
        if (cpu->ledgeTimer > 12) {
            if (fabsf(target->x - cpu->x) < 28.0f && fabsf(target->y - cpu->y) < 24.0f) {
                startAttack(cpu, false, false, false, cpu->ledgeDir < 0, cpu->ledgeDir > 0);
            } else if (rand() % 2 == 0) {
                releaseLedge(cpu, true);
            } else {
                performJump(cpu);
            }
        }
        return;
    }

    // 1. Recupero se fuori dal bordo
    const Platform *mainPlat = &STAGES[g_game.stage].platforms[0];
    float safeCenterX = mainPlat->x + mainPlat->w * 0.5f;

    if (cpu->y > 148.0f || cpu->x < 24.0f || cpu->x > 232.0f) {
        int dirToCenter = (safeCenterX > cpu->x) ? 1 : -1;
        cpu->facing = dirToCenter;
        cpu->vx = dirToCenter * moveSpd;
        if (cpu->vy > 0.5f && cpu->jumpsLeft > 0) {
            performJump(cpu);
        } else if (cpu->jumpsLeft == 0 && cpu->vy > 1.0f && cpu->attackTimer == 0) {
            startAttack(cpu, true, true, false, false, false);
        }
        return;
    }

    int actionChance = (g_game.difficulty == DIFF_EASY) ? 26 : ((g_game.difficulty == DIFF_MEDIUM) ? 13 : 6);

    // 2. Raccogli arma vicina
    if (!cpu->hasWeapon && g_game.pickup.active && g_game.difficulty != DIFF_EASY) {
        float wdx = g_game.pickup.x - cpu->x;
        if (fabsf(wdx) < 85.0f) {
            cpu->facing = (wdx > 0) ? 1 : -1;
            cpu->vx = cpu->facing * moveSpd;
            if (g_game.pickup.y < cpu->y - 16.0f && cpu->onGround && (rand() % actionChance == 0)) {
                performJump(cpu);
            }
            handleWeaponAction(cpu);
            return;
        }
    }

    // 3. Schiva attacchi vicini
    if (target->attackTimer > 6 && fabsf(target->x - cpu->x) < 28.0f && fabsf(target->y - cpu->y) < 20.0f) {
        if (g_game.difficulty != DIFF_EASY && (rand() % (actionChance * 2) == 0)) {
            performDodge(cpu, -cpu->facing, 0);
            return;
        }
    }

    // 4. Inseguimento e attacchi direzionali
    float dx = target->x - cpu->x;
    float dy = target->y - cpu->y;

    if (fabsf(dx) > 23.0f) {
        cpu->facing = (dx > 0) ? 1 : -1;
        float speedScale = (g_game.difficulty == DIFF_EASY) ? 0.65f : ((g_game.difficulty == DIFF_MEDIUM) ? 0.85f : 1.0f);
        cpu->vx = cpu->facing * moveSpd * speedScale;
    } else {
        cpu->facing = (dx >= 0) ? 1 : -1;
        if (cpu->attackTimer == 0 && (rand() % actionChance == 0)) {
            bool useHeavy = (target->damage >= 70 && (rand() % 2 == 0));
            bool upHeld = (dy < -16.0f);
            bool downHeld = (dy > 14.0f);
            bool leftH = (!upHeld && !downHeld && dx < 0);
            bool rightH = (!upHeld && !downHeld && dx >= 0);
            startAttack(cpu, useHeavy, upHeld, downHeld, leftH, rightH);
        }
    }

    if (dy < -28.0f && (cpu->onGround || cpu->onWall) && (rand() % (actionChance + 4) == 0)) {
        performJump(cpu);
    }
}

void updateMatchPhysics(void) {
    if (g_game.hitstopTimer > 0) {
        g_game.hitstopTimer--;
        return;
    }

    if (g_game.screenShakeTimer > 0) {
        g_game.screenShakeTimer--;
        if (g_game.screenShakeTimer == 0) g_game.screenShakeMag = 0.0f;
    }

    if (g_game.koBeam.active) {
        g_game.koBeam.timer--;
        if (g_game.koBeam.timer <= 0) g_game.koBeam.active = false;
    }

    g_game.matchTimer++;

    // Spawn periodico spada luminosa
    if (!g_game.pickup.active) {
        g_game.weaponSpawnTimer--;
        if (g_game.weaponSpawnTimer <= 0) {
            g_game.pickup.active = true;
            g_game.pickup.x = 65.0f + (float)(rand() % 126);
            g_game.pickup.y = 10.0f;
            g_game.pickup.vy = 0.85f;
            g_game.pickup.bobTimer = 0.0f;
            g_game.weaponSpawnTimer = 400;
        }
    } else {
        g_game.pickup.bobTimer += 0.12f;
        const StageInfo *st = &STAGES[g_game.stage];
        bool landed = false;
        for (int i = 0; i < st->platformCount; i++) {
            const Platform *p = &st->platforms[i];
            if (g_game.pickup.x > p->x + 6 && g_game.pickup.x < p->x + p->w - 6) {
                if (g_game.pickup.y + 8 >= p->y && g_game.pickup.y <= p->y + 6) {
                    g_game.pickup.y = p->y - 8;
                    landed = true;
                    break;
                }
            }
        }
        if (!landed) {
            g_game.pickup.y += g_game.pickup.vy;
            if (g_game.pickup.y > 220.0f) g_game.pickup.active = false;
        }
    }

    // Armi lanciate
    for (int i = 0; i < MAX_THROWN; i++) {
        ThrownWeapon *tw = &g_game.thrown[i];
        if (!tw->active) continue;

        tw->x += tw->vx;
        tw->y += tw->vy;
        tw->vy += 0.14f;
        tw->angle += 0.35f;
        tw->life--;

        Fighter *target = &g_game.fighters[1 - tw->ownerId];
        if (target->dodgeTimer == 0 && target->invulnSpawnTimer == 0) {
            if (checkOverlap(tw->x - 7, tw->y - 7, 14, 14, target->x, target->y, target->w, target->h)) {
                applyHit(&g_game.fighters[tw->ownerId], target, 7, 2.0f, 35.0f, false);
                tw->active = false;
                continue;
            }
        }

        if (tw->life <= 0 || tw->y > 220.0f || tw->x < -40.0f || tw->x > 296.0f) {
            tw->active = false;
        }
    }

    if (g_game.fighters[1].isCpu) {
        updateCpuAi(&g_game.fighters[1], &g_game.fighters[0]);
    }

    updateSingleFighter(&g_game.fighters[0]);
    updateSingleFighter(&g_game.fighters[1]);

    if (g_game.state == STATE_PLAYING) {
        checkFighterAttacks(&g_game.fighters[0], &g_game.fighters[1]);
        checkFighterAttacks(&g_game.fighters[1], &g_game.fighters[0]);
    }

    for (int i = 0; i < MAX_PARTICLES; i++) {
        Particle *p = &g_game.particles[i];
        if (!p->active) continue;
        p->x += p->vx;
        p->y += p->vy;
        p->vx *= 0.93f;
        p->vy *= 0.93f;
        p->life--;
        if (p->life <= 0) p->active = false;
    }

    // Telecamera dinamica morbida
    float midX = (g_game.fighters[0].x + g_game.fighters[1].x) * 0.5f + FIGHTER_W * 0.5f;
    float midY = (g_game.fighters[0].y + g_game.fighters[1].y) * 0.5f + FIGHTER_H * 0.5f;
    if (midX < 88.0f) midX = 88.0f;
    if (midX > 168.0f) midX = 168.0f;
    if (midY < 76.0f) midY = 76.0f;
    if (midY > 122.0f) midY = 122.0f;

    float dist = fabsf(g_game.fighters[0].x - g_game.fighters[1].x);
    float targetZoom = 1.10f - (dist / 430.0f);
    if (targetZoom < 0.88f) targetZoom = 0.88f;
    if (targetZoom > 1.10f) targetZoom = 1.10f;

    g_game.camX += (midX - g_game.camX) * 0.12f;
    g_game.camY += (midY - g_game.camY) * 0.12f;
    g_game.camZoom += (targetZoom - g_game.camZoom) * 0.08f;
}
