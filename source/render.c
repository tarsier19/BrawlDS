#include "render.h"
#include "textures.h"
#include "game.h"
#include "net.h"
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <string.h>
#include <stdarg.h>

static int g_zOrder = 0;
static int g_alphaPolyId = 1;

// Offset di screen shake calcolato UNA volta per frame (in pixel interi):
// tutti i vertici di tutti i poligoni si spostano insieme, quindi le forme non si deformano.
static float g_shakeX = 0.0f;
static float g_shakeY = 0.0f;

// Generatore casuale solo per effetti visivi: non tocca rand(), che fa parte della
// simulazione deterministica condivisa con l'altro DS nel gioco in rete.
static u32 g_fxSeed = 0x1234567u;
static int fxRand(void) {
    g_fxSeed = g_fxSeed * 1664525u + 1013904223u;
    return (int)((g_fxSeed >> 16) & 0x7FFF);
}

// Arrotondamento al pixel piu' vicino (il cast (int) tronca verso zero e sposta in modo
// diverso le coordinate negative e positive, facendo "tremare" i bordi dei poligoni).
static inline int px(float v) {
    int r = (int)floorf(v + 0.5f);
    if (r < -4000) r = -4000;
    if (r > 4000) r = 4000;
    return r;
}

// Coordinate esatte della mano impugnante nello sprite 64x64 per ogni posa
static const float kHandSocketX[POSE_COUNT] = { 39.0f, 44.0f, 24.0f, 42.0f, 42.0f, 50.0f };
static const float kHandSocketY[POSE_COUNT] = { 41.0f, 39.0f, 40.0f, 33.0f, 21.0f, 36.0f };

void renderInitSystem(void) {
    videoSetMode(MODE_0_3D);
    consoleDemoInit();

    glInit();
    glEnable(GL_ANTIALIAS);
    glEnable(GL_BLEND);
    glClearColor(6, 17, 29, 31);
    glClearPolyID(63);
    glClearDepth(0x7FFF);
    glViewport(0, 0, 255, 191);

    glMatrixMode(GL_PROJECTION);
    glLoadIdentity();
    glOrthof32(0, 256, 192, 0, inttof32(-8), inttof32(8));

    glMatrixMode(GL_MODELVIEW);
    glLoadIdentity();
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));

    texturesInitAll();
}

static void setOpaqueMode(void) {
    glPolyFmt(POLY_ALPHA(31) | POLY_CULL_NONE | POLY_ID(0));
}

static void setAlphaMode(int alpha) {
    if (alpha < 1) alpha = 1;
    if (alpha > 30) alpha = 30;
    g_alphaPolyId++;
    if (g_alphaPolyId > 61) g_alphaPolyId = 1;
    glPolyFmt(POLY_ALPHA(alpha) | POLY_CULL_NONE | POLY_ID(g_alphaPolyId));
}

static void drawQuadRaw(float x, float y, float w, float h, u16 color) {
    if (g_zOrder < 30000) g_zOrder++;
    glBindTexture(0, 0);
    glColor(color);
    glBegin(GL_QUADS);
        glVertex3v16(px(x), px(y), g_zOrder);
        glVertex3v16(px(x + w), px(y), g_zOrder);
        glVertex3v16(px(x + w), px(y + h), g_zOrder);
        glVertex3v16(px(x), px(y + h), g_zOrder);
    glEnd();
}

static void drawPoly4Raw(float x0, float y0, float x1, float y1,
                         float x2, float y2, float x3, float y3, u16 color) {
    if (g_zOrder < 30000) g_zOrder++;
    glBindTexture(0, 0);
    glColor(color);
    glBegin(GL_QUADS);
        glVertex3v16(px(x0), px(y0), g_zOrder);
        glVertex3v16(px(x1), px(y1), g_zOrder);
        glVertex3v16(px(x2), px(y2), g_zOrder);
        glVertex3v16(px(x3), px(y3), g_zOrder);
    glEnd();
}

static void drawTexturedQuadRaw(int texId, float x, float y, float w, float h,
                                float u0, float v0, float u1, float v1, u16 tint) {
    if (g_zOrder < 30000) g_zOrder++;
    glBindTexture(0, texId);
    glColor(tint);
    glBegin(GL_QUADS);
        glTexCoord2t16(floattot16(u0), floattot16(v0));
        glVertex3v16(px(x), px(y), g_zOrder);

        glTexCoord2t16(floattot16(u1), floattot16(v0));
        glVertex3v16(px(x + w), px(y), g_zOrder);

        glTexCoord2t16(floattot16(u1), floattot16(v1));
        glVertex3v16(px(x + w), px(y + h), g_zOrder);

        glTexCoord2t16(floattot16(u0), floattot16(v1));
        glVertex3v16(px(x), px(y + h), g_zOrder);
    glEnd();
}

static void drawTriRaw(float x1, float y1, float x2, float y2, float x3, float y3, u16 color) {
    if (g_zOrder < 30000) g_zOrder++;
    glBindTexture(0, 0);
    glColor(color);
    glBegin(GL_TRIANGLES);
        glVertex3v16(px(x1), px(y1), g_zOrder);
        glVertex3v16(px(x2), px(y2), g_zOrder);
        glVertex3v16(px(x3), px(y3), g_zOrder);
    glEnd();
}

static void worldToScreen(float wx, float wy, float *sx, float *sy) {
    *sx = (wx - g_game.camX) * g_game.camZoom + 128.0f + g_shakeX;
    *sy = (wy - g_game.camY) * g_game.camZoom + 96.0f + g_shakeY;
}

static void drawWorldRect(float wx, float wy, float ww, float wh, u16 color) {
    float sx, sy;
    worldToScreen(wx, wy, &sx, &sy);
    drawQuadRaw(sx, sy, ww * g_game.camZoom, wh * g_game.camZoom, color);
}

static void drawWorldTex(int texId, float wx, float wy, float ww, float wh,
                         float u0, float v0, float u1, float v1, u16 tint) {
    float sx, sy;
    worldToScreen(wx, wy, &sx, &sy);
    drawTexturedQuadRaw(texId, sx, sy, ww * g_game.camZoom, wh * g_game.camZoom, u0, v0, u1, v1, tint);
}

static void drawWorldTri(float x1, float y1, float x2, float y2, float x3, float y3, u16 color) {
    float sx1, sy1, sx2, sy2, sx3, sy3;
    worldToScreen(x1, y1, &sx1, &sy1);
    worldToScreen(x2, y2, &sx2, &sy2);
    worldToScreen(x3, y3, &sx3, &sy3);
    drawTriRaw(sx1, sy1, sx2, sy2, sx3, sy3, color);
}

static void drawWorldPoly4(float x0, float y0, float x1, float y1,
                           float x2, float y2, float x3, float y3, u16 color) {
    float sx0, sy0, sx1, sy1, sx2, sy2, sx3, sy3;
    worldToScreen(x0, y0, &sx0, &sy0);
    worldToScreen(x1, y1, &sx1, &sy1);
    worldToScreen(x2, y2, &sx2, &sy2);
    worldToScreen(x3, y3, &sx3, &sy3);
    drawPoly4Raw(sx0, sy0, sx1, sy1, sx2, sy2, sx3, sy3, color);
}

// Disegna l'arma (texture WEAPON_TEX_W x WEAPON_TEX_H) ruotata attorno al punto di impugnatura (handX, handY)
static void drawRotatedWeapon(int texId, float handX, float handY, float bladeLen, float handleLen,
                              float halfWidth, float angleDeg, int facing, u16 tint) {
    float rad = angleDeg * 3.14159f / 180.0f;
    float dirX = sinf(rad);
    float dirY = -cosf(rad);
    float perpX = cosf(rad) * halfWidth;
    float perpY = sinf(rad) * halfWidth;

    float tipX = handX + dirX * bladeLen;
    float tipY = handY + dirY * bladeLen;
    float pomX = handX - dirX * handleLen;
    float pomY = handY - dirY * handleLen;

    float sx0, sy0, sx1, sy1, sx2, sy2, sx3, sy3;
    worldToScreen(tipX - perpX, tipY - perpY, &sx0, &sy0);
    worldToScreen(tipX + perpX, tipY + perpY, &sx1, &sy1);
    worldToScreen(pomX + perpX, pomY + perpY, &sx2, &sy2);
    worldToScreen(pomX - perpX, pomY - perpY, &sx3, &sy3);

    int u0 = (facing == 1) ? 0 : WEAPON_TEX_W;
    int u1 = (facing == 1) ? WEAPON_TEX_W : 0;

    if (g_zOrder < 30000) g_zOrder++;
    glBindTexture(0, texId);
    glColor(tint);
    glBegin(GL_QUADS);
        glTexCoord2t16(inttot16(u0), inttot16(0));
        glVertex3v16(px(sx0), px(sy0), g_zOrder);
        glTexCoord2t16(inttot16(u1), inttot16(0));
        glVertex3v16(px(sx1), px(sy1), g_zOrder);
        glTexCoord2t16(inttot16(u1), inttot16(WEAPON_TEX_H));
        glVertex3v16(px(sx2), px(sy2), g_zOrder);
        glTexCoord2t16(inttot16(u0), inttot16(WEAPON_TEX_H));
        glVertex3v16(px(sx3), px(sy3), g_zOrder);
    glEnd();
}

// Scia a mezzaluna rastremata 
static void drawTaperedSlash(float cx, float cy, float radius, float maxThickness,
                             float startDeg, float endDeg, int alpha, u16 outerCol, u16 coreCol) {
    if (alpha < 2) return;
    int segments = (int)(fabsf(endDeg - startDeg) / 16.0f) + 3;
    if (segments > 22) segments = 22;
    float step = (endDeg - startDeg) / (float)segments;

    for (int i = 0; i < segments; i++) {
        float t0 = (float)i / (float)segments;
        float t1 = (float)(i + 1) / (float)segments;

        float thick0 = sinf(t0 * 3.14159f) * maxThickness;
        float thick1 = sinf(t1 * 3.14159f) * maxThickness;

        float a0 = (startDeg + i * step) * 3.14159f / 180.0f;
        float a1 = (startDeg + (i + 1) * step) * 3.14159f / 180.0f;

        float x0In, y0In, x0Out, y0Out, x1In, y1In, x1Out, y1Out;
        worldToScreen(cx + cosf(a0) * (radius - thick0), cy + sinf(a0) * (radius - thick0), &x0In, &y0In);
        worldToScreen(cx + cosf(a0) * radius,            cy + sinf(a0) * radius,            &x0Out, &y0Out);
        worldToScreen(cx + cosf(a1) * (radius - thick1), cy + sinf(a1) * (radius - thick1), &x1In, &y1In);
        worldToScreen(cx + cosf(a1) * radius,            cy + sinf(a1) * radius,            &x1Out, &y1Out);

        setAlphaMode(alpha);
        drawPoly4Raw(x0In, y0In, x0Out, y0Out, x1Out, y1Out, x1In, y1In, outerCol);

        worldToScreen(cx + cosf(a0) * (radius - thick0 * 0.35f), cy + sinf(a0) * (radius - thick0 * 0.35f), &x0In, &y0In);
        worldToScreen(cx + cosf(a1) * (radius - thick1 * 0.35f), cy + sinf(a1) * (radius - thick1 * 0.35f), &x1In, &y1In);
        setAlphaMode((alpha + 8 > 30) ? 30 : (alpha + 8));
        drawPoly4Raw(x0In, y0In, x0Out, y0Out, x1Out, y1Out, x1In, y1In, coreCol);
    }
    setOpaqueMode();
}

// Sfondo e architettura completa di VALHOLM (stile Super Mario Bros / )
static void drawValholmStage(void) {
    setOpaqueMode();
    // 1. Cielo luminoso celeste -> azzurro chiaro -> foschia dorata all'orizzonte
    drawQuadRaw(0, 0,   256, 48,  RGB15(6, 17, 29));
    drawQuadRaw(0, 48,  256, 48,  RGB15(10, 22, 31));
    drawQuadRaw(0, 96,  256, 48,  RGB15(16, 26, 31));
    drawQuadRaw(0, 144, 256, 48,  RGB15(23, 29, 31));

    // Raggi solari diagonali
    setAlphaMode(8);
    drawPoly4Raw(18, 0,  64, 0,  160, 192, 108, 192, RGB15(31, 31, 27));
    drawPoly4Raw(110, 0, 152, 0, 248, 192, 196, 192, RGB15(31, 31, 28));
    setOpaqueMode();

    // 2. Nuvole volumetriche pixel-art in parallasse
    float cloudScroll = (float)(g_game.matchTimer % 2048) * 0.08f;
    float c1x = fmodf(24.0f + cloudScroll, 300.0f) - 44.0f;
    float c2x = fmodf(155.0f + cloudScroll * 0.7f, 300.0f) - 44.0f;
    float c3x = fmodf(88.0f + cloudScroll * 1.15f, 300.0f) - 44.0f;
    drawTexturedQuadRaw(texCloud, c1x, 22.0f, 54.0f, 27.0f, 0, 0, 64, 32, RGB15(31, 31, 31));
    drawTexturedQuadRaw(texCloud, c2x, 38.0f, 44.0f, 22.0f, 0, 0, 64, 32, RGB15(29, 30, 31));
    drawTexturedQuadRaw(texCloud, c3x, 62.0f, 38.0f, 19.0f, 0, 0, 64, 32, RGB15(27, 29, 31));

    // 3. Isole fluttuanti del Valhalla sullo sfondo con cascate animate!
    float parX = -(g_game.camX - 128.0f) * 0.16f;

    // Isola lontana sinistra
    float lx = 18.0f + parX;
    drawPoly4Raw(lx, 106, lx + 46, 106, lx + 34, 132, lx + 12, 132, RGB15(12, 17, 23));
    drawQuadRaw(lx - 2, 102, 50, 5, RGB15(9, 24, 13));
    // Tempietto e albero dorato
    drawQuadRaw(lx + 10, 88, 6, 14, RGB15(23, 25, 28));
    drawQuadRaw(lx + 24, 88, 6, 14, RGB15(23, 25, 28));
    drawTriRaw(lx + 6, 88, lx + 34, 88, lx + 20, 79, RGB15(26, 20, 8));
    // Cascata animata sinistra
    int wfPhase = (g_game.matchTimer / 4) % 4;
    drawQuadRaw(lx + 30, 106, 5, 62, RGB15(14, 27, 31));
    drawQuadRaw(lx + 31, 106 + wfPhase * 3, 2, 54, RGB15(28, 31, 31));

    // Isola lontana destra
    float rx = 192.0f + parX;
    drawPoly4Raw(rx, 98, rx + 50, 98, rx + 36, 126, rx + 14, 126, RGB15(12, 17, 23));
    drawQuadRaw(rx - 2, 94, 54, 5, RGB15(9, 24, 13));
    drawQuadRaw(rx + 16, 78, 18, 16, RGB15(21, 24, 27));
    drawTriRaw(rx + 13, 78, rx + 37, 78, rx + 25, 68, RGB15(26, 20, 8));
    // Cascata animata destra
    drawQuadRaw(rx + 10, 98, 5, 68, RGB15(14, 27, 31));
    drawQuadRaw(rx + 11, 98 + wfPhase * 3, 2, 60, RGB15(28, 31, 31));

    // 4. Colonne marmoree e stendardi cremisi/oro del Valhalla dietro l'arena
    const Platform *mainPlat = &STAGES[STAGE_VALHOLM].platforms[0];
    float px1 = mainPlat->x + 26.0f;
    float px2 = mainPlat->x + mainPlat->w - 36.0f;
    float deckY = mainPlat->y;

    // Colonna sinistra + stendardo
    drawWorldRect(px1, deckY - 38.0f, 10.0f, 38.0f, RGB15(22, 24, 27));
    drawWorldRect(px1 + 2.0f, deckY - 38.0f, 3.0f, 38.0f, RGB15(29, 30, 31));
    drawWorldRect(px1 - 2.0f, deckY - 41.0f, 14.0f, 4.0f, RGB15(30, 21, 4));
    drawWorldRect(px1 + 1.0f, deckY - 34.0f, 8.0f, 20.0f, RGB15(24, 4, 6));
    drawWorldRect(px1 + 4.0f, deckY - 32.0f, 2.0f, 14.0f, RGB15(30, 21, 4));

    // Colonna destra + stendardo
    drawWorldRect(px2, deckY - 38.0f, 10.0f, 38.0f, RGB15(22, 24, 27));
    drawWorldRect(px2 + 2.0f, deckY - 38.0f, 3.0f, 38.0f, RGB15(29, 30, 31));
    drawWorldRect(px2 - 2.0f, deckY - 41.0f, 14.0f, 4.0f, RGB15(30, 21, 4));
    drawWorldRect(px2 + 1.0f, deckY - 34.0f, 8.0f, 20.0f, RGB15(24, 4, 6));
    drawWorldRect(px2 + 4.0f, deckY - 32.0f, 2.0f, 14.0f, RGB15(30, 21, 4));

    // 5. Parte inferiore rastremata dell'Isola Fluttuante di Valholm (speroni rocciosi + cristallo!)
    float ix0 = mainPlat->x;
    float ix1 = mainPlat->x + mainPlat->w;
    float iy0 = mainPlat->y + 24.0f;
    float midX = (ix0 + ix1) * 0.5f;

    drawWorldPoly4(ix0 + 10.0f, iy0, ix1 - 10.0f, iy0, midX + 34.0f, iy0 + 26.0f, midX - 34.0f, iy0 + 26.0f, RGB15(9, 12, 17));
    drawWorldTri(midX - 34.0f, iy0 + 26.0f, midX + 34.0f, iy0 + 26.0f, midX, iy0 + 44.0f, RGB15(6, 8, 12));
    drawWorldTri(ix0 + 22.0f, iy0, ix0 + 48.0f, iy0, ix0 + 34.0f, iy0 + 22.0f, RGB15(7, 9, 14));
    drawWorldTri(ix1 - 48.0f, iy0, ix1 - 22.0f, iy0, ix1 - 34.0f, iy0 + 22.0f, RGB15(7, 9, 14));

    // Cristallo luminoso di levitazione sotto il centro dell'isola
    drawWorldTri(midX - 5.0f, iy0 + 38.0f, midX + 5.0f, iy0 + 38.0f, midX, iy0 + 50.0f, RGB15(6, 28, 31));
    drawWorldTri(midX - 2.0f, iy0 + 38.0f, midX + 2.0f, iy0 + 38.0f, midX, iy0 + 48.0f, RGB15(24, 31, 31));

    // 6. Corpo principale dell'Isola di Valholm con texture 64x64 erba + marmo + pietra
    int uRep = (int)(mainPlat->w * 0.68f);
    drawWorldTex(texStageTile[STAGE_VALHOLM], mainPlat->x, mainPlat->y, mainPlat->w, 30.0f,
                 0, 0, uRep, 64, RGB15(31, 31, 31));

    // Bordi angolari dorati evidenziati per l'aggrappo (Ledge Grab Corner Caps)
    drawWorldRect(ix0 - 1.0f, mainPlat->y + 1.0f, 5.0f, 8.0f, RGB15(30, 21, 4));
    drawWorldRect(ix0,        mainPlat->y + 2.0f, 3.0f, 3.0f, RGB15(31, 29, 13));
    drawWorldRect(ix1 - 4.0f, mainPlat->y + 1.0f, 5.0f, 8.0f, RGB15(30, 21, 4));
    drawWorldRect(ix1 - 3.0f, mainPlat->y + 2.0f, 3.0f, 3.0f, RGB15(31, 29, 13));

    // 7. Piattaforma fluttuante centrale (Soft Platform marmo e oro)
    const Platform *softP = &STAGES[STAGE_VALHOLM].platforms[1];
    drawWorldTex(texSoftPlatform, softP->x, softP->y - 2.0f, softP->w, 16.0f,
                 0, 0, 64, 32, RGB15(31, 31, 31));
}

static void drawStageBackground(StageId stageId) {
    if (stageId == STAGE_VALHOLM) {
        drawValholmStage();
        return;
    }

    if (stageId == STAGE_FANGWILD) {
        setOpaqueMode();
        drawQuadRaw(0, 0,   256, 64,  RGB15(3, 10, 12));
        drawQuadRaw(0, 64,  256, 64,  RGB15(6, 17, 17));
        drawQuadRaw(0, 128, 256, 64,  RGB15(10, 23, 20));
        drawWorldRect(18, 40, 22, 160, RGB15(4, 9, 9));
        drawWorldRect(216, 35, 24, 165, RGB15(4, 9, 9));
        drawWorldTri(54, 144, 62, 128, 70, 144, RGB15(6, 30, 28));
        drawWorldTri(186, 144, 194, 126, 202, 144, RGB15(6, 30, 28));
    } else {
        setOpaqueMode();
        drawQuadRaw(0, 0,   256, 64,  RGB15(2, 4, 12));
        drawQuadRaw(0, 64,  256, 64,  RGB15(5, 7, 18));
        drawQuadRaw(0, 128, 256, 64,  RGB15(9, 9, 24));
        drawQuadRaw(28, 18, 28, 28, RGB15(27, 29, 31));
        for (int i = 0; i < 16; i++) {
            int sx = (i * 53 + 17) % 250;
            int sy = (i * 29 + 11) % 105;
            u16 sc = ((g_game.matchTimer + i * 7) % 30 < 15) ? RGB15(31, 31, 31) : RGB15(14, 16, 24);
            drawQuadRaw((float)sx, (float)sy, 2, 2, sc);
        }
    }

    const StageInfo *st = &STAGES[stageId];
    for (int i = 0; i < st->platformCount; i++) {
        const Platform *p = &st->platforms[i];
        if (!p->isSoft) {
            float pillarH = 220.0f - p->y;
            if (pillarH < p->h) pillarH = p->h;
            int uRep = (int)(p->w * 0.65f);
            int vRep = (int)(pillarH * 0.65f);
            drawWorldTex(texStageTile[stageId], p->x, p->y, p->w, pillarH,
                         0, 0, uRep, vRep, RGB15(31, 31, 31));
        } else {
            drawWorldTex(texSoftPlatform, p->x, p->y - 2.0f, p->w, 16.0f,
                         0, 0, 64, 32, RGB15(31, 31, 31));
        }
    }
}

static void drawFighter(const Fighter *f) {
    const LegendInfo *leg = &LEGENDS[f->legend];

    if (f->invulnSpawnTimer > 0 && (f->invulnSpawnTimer % 6 < 3)) return;

    // Effetto anello Gravity Cancel in aria
    if (f->gcRingTimer > 0) {
        setAlphaMode(f->gcRingTimer + 8);
        drawWorldRect(f->x - 5.0f, f->y + f->h - 1.0f, f->w + 10.0f, 3.0f, RGB15(8, 30, 31));
        setOpaqueMode();
    }

    // Scia Dodge
    if (f->dodgeTimer > 0) {
        setAlphaMode(11);
        drawWorldRect(f->prevX - 2.0f, f->prevY - 8.0f, f->w + 4.0f, f->h + 8.0f, RGB15(16, 28, 31));
        setOpaqueMode();
    }

    u16 tint = RGB15(31, 31, 31);
    if (f->hitstunTimer > 10) tint = RGB15(31, 14, 14);
    else if (f->dodgeTimer > 0) tint = RGB15(20, 30, 31);

    // Selezione della posa 64x64 dedicata!
    FighterPose pose = POSE_IDLE;
    bool isAttacking = (f->attackTimer > 0 && f->attackTotalFrames > 0);
    float atkProg = 0.0f;

    if (isAttacking) {
        atkProg = 1.0f - ((float)f->attackTimer / (float)f->attackTotalFrames);
        pose = (atkProg >= 0.20f) ? POSE_ATTACK : POSE_IDLE;
    } else if (f->onLedge) {
        pose = POSE_LEDGE;
    } else if (!f->onGround) {
        pose = POSE_AIR;
    } else if (fabsf(f->vx) > 0.35f) {
        pose = (((int)f->animTimer) % 2 == 0) ? POSE_RUN1 : POSE_RUN2;
    }

    // Sprite nel mondo: 28x28 unita' (personaggi piu' piccoli rispetto all'arena)
    const float sprW = SPRITE_WORLD_SIZE;
    const float sprH = SPRITE_WORLD_SIZE;
    float centerX = f->x + f->w * 0.5f;
    float footY   = f->y + f->h;

    float drawX = centerX - sprW * 0.5f;
    float drawY = footY - sprH + 1.2f;

    // Se appeso al bordo (POSE_LEDGE), allinea le mani (x=42, y=21 nello sprite) esattamente sul bordo!
    if (pose == POSE_LEDGE) {
        const Platform *p = &STAGES[g_game.stage].platforms[f->ledgePlatformIdx];
        float edgeX = (f->ledgeDir == 1) ? p->x : (p->x + p->w);
        float edgeY = p->y;
        // Nello sprite 64x64, la mano e' a (42/64)*sprW dal bordo sinistro e (21/64)*sprH dall'alto
        float handRelX = (42.0f / 64.0f) * sprW;
        float handRelY = (21.0f / 64.0f) * sprH;
        drawX = (f->ledgeDir == 1) ? (edgeX - handRelX) : (edgeX - (sprW - handRelX));
        drawY = edgeY - handRelY;
    }

    const float T = (float)CHAR_TEX_SIZE;
    float u0 = (f->facing == 1) ? 0.0f : T;
    float u1 = (f->facing == 1) ? T : 0.0f;

    // Ombra morbida a terra sotto il personaggio
    if (f->onGround && !f->onLedge) {
        setAlphaMode(9);
        drawWorldPoly4(centerX - 7.0f, footY - 0.5f, centerX + 7.0f, footY - 0.5f,
                       centerX + 5.0f, footY + 1.5f, centerX - 5.0f, footY + 1.5f, RGB15(2, 3, 8));
        setOpaqueMode();
    }

    // 1. Sprite del personaggio (texture filtrata CHAR_TEX_SIZE x CHAR_TEX_SIZE)
    drawWorldTex(texLegendPose[f->legend][pose], drawX, drawY, sprW, sprH, u0, 0, u1, T, tint);

    // 2. Calcola la posizione esatta della mano nel mondo per l'arma impugnata
    float sockX = kHandSocketX[pose];
    float sockY = kHandSocketY[pose];
    float relX = (f->facing == 1) ? (sockX / 64.0f) : ((64.0f - sockX) / 64.0f);
    float relY = sockY / 64.0f;
    float handWorldX = drawX + relX * sprW;
    float handWorldY = drawY + relY * sprH;

    const MoveDef *mv = (isAttacking && f->currentAttack > ATK_NONE && f->currentAttack <= ATK_MOVE_COUNT)
                        ? &MOVES[f->currentAttack - 1] : NULL;
    int elapsed = f->attackTotalFrames - f->attackTimer;

    // 3. Arma impugnata: ruota attorno alla mano seguendo la mossa in corso
    if (f->hasWeapon && pose != POSE_LEDGE) {
        float weaponAngleDeg = f->facing * -28.0f;
        float weaponBladeLen = 17.0f;

        if (pose == POSE_RUN1 || pose == POSE_RUN2) {
            weaponAngleDeg = f->facing * -42.0f;
        } else if (pose == POSE_AIR) {
            weaponAngleDeg = f->facing * ((f->vy < 0) ? -48.0f : -18.0f);
        }

        if (mv) {
            float a;
            if (elapsed < mv->startup) {
                // Caricamento: l'arma arretra oltre il punto di partenza
                float wind = (float)elapsed / (float)mv->startup;
                a = mv->wpnStart - 30.0f * wind * (mv->wpnEnd >= mv->wpnStart ? 1.0f : -1.0f);
            } else if (elapsed < mv->startup + mv->active) {
                float sw = (float)(elapsed - mv->startup + 1) / (float)mv->active;
                float ease = 1.0f - (1.0f - sw) * (1.0f - sw);
                a = mv->wpnStart + (mv->wpnEnd - mv->wpnStart) * ease;
                weaponBladeLen = ATK_IS_HEAVY(f->currentAttack) ? 21.0f : 19.0f;
            } else {
                int recTotal = f->attackTotalFrames - mv->startup - mv->active;
                float rec = (recTotal > 0) ? (float)(elapsed - mv->startup - mv->active) / (float)recTotal : 1.0f;
                if (rec > 1.0f) rec = 1.0f;
                a = mv->wpnEnd + (-28.0f - mv->wpnEnd) * rec * rec;
            }
            weaponAngleDeg = f->facing * a;
        }

        drawRotatedWeapon(texLegendWeapon[f->legend], handWorldX, handWorldY,
                          weaponBladeLen, 5.0f, 5.5f, weaponAngleDeg, f->facing, tint);
    }

    // 4. Scia dell'attacco: forma e direzione diverse per ognuna delle 24 mosse
    if (mv && elapsed >= mv->startup - 1) {
        bool heavy = ATK_IS_HEAVY(f->currentAttack);
        u16 outerCol = heavy ? leg->sigColor : (f->hasWeapon ? leg->weaponColor : RGB15(31, 25, 6));
        u16 coreCol  = RGB15(31, 31, 31);

        int swingFrames = mv->active + 3;
        float prog = (float)(elapsed - mv->startup + 1) / (float)swingFrames;
        if (prog < 0.0f) prog = 0.0f;
        if (prog <= 1.25f) {
            float grow = (prog > 1.0f) ? 1.0f : prog;
            int alpha = (int)((1.0f - prog * 0.7f) * 24.0f);
            float reach = f->hasWeapon ? 4.0f : 0.0f;

            float cx = centerX + f->facing * mv->arcCx;
            float cy = f->y + f->h * 0.5f + mv->arcCy;
            float aS = mv->arcStart;
            float aE = mv->arcStart + (mv->arcEnd - mv->arcStart) * grow;
            if (f->facing == -1) {      // specchia gli angoli per chi guarda a sinistra
                aS = 180.0f - aS;
                aE = 180.0f - aE;
            }
            drawTaperedSlash(cx, cy, mv->arcRadius + reach, mv->arcThick, aS, aE, alpha, outerCol, coreCol);
            if (heavy) {
                drawTaperedSlash(cx, cy, mv->arcRadius * 0.68f + reach, mv->arcThick * 0.6f, aS, aE,
                                 alpha - 4, coreCol, outerCol);
            }
        }
    }
}

static u16 getDamageColor(int dmg) {
    if (dmg >= 150) return RGB15(22, 2, 2);
    if (dmg >= 105) return RGB15(31, 5, 4);
    if (dmg >= 65)  return RGB15(31, 16, 3);
    if (dmg >= 30)  return RGB15(31, 28, 7);
    return RGB15(31, 31, 31);
}

static void drawPortraitDamageArc(float cx, float cy, float rIn, float rOut, u16 fillCol) {
    int segs = 7;
    float startDeg = -75.0f;
    float endDeg   = 85.0f;
    float step = (endDeg - startDeg) / (float)segs;

    for (int i = 0; i < segs; i++) {
        float a0 = (startDeg + i * step) * 3.14159f / 180.0f;
        float a1 = (startDeg + (i + 1) * step) * 3.14159f / 180.0f;

        drawPoly4Raw(cx + cosf(a0) * (rIn - 1.0f),  cy + sinf(a0) * (rIn - 1.0f),
                     cx + cosf(a0) * (rOut + 1.0f), cy + sinf(a0) * (rOut + 1.0f),
                     cx + cosf(a1) * (rOut + 1.0f), cy + sinf(a1) * (rOut + 1.0f),
                     cx + cosf(a1) * (rIn - 1.0f),  cy + sinf(a1) * (rIn - 1.0f),
                     RGB15(3, 4, 8));

        drawPoly4Raw(cx + cosf(a0) * rIn,  cy + sinf(a0) * rIn,
                     cx + cosf(a0) * rOut, cy + sinf(a0) * rOut,
                     cx + cosf(a1) * rOut, cy + sinf(a1) * rOut,
                     cx + cosf(a1) * rIn,  cy + sinf(a1) * rIn,
                     fillCol);
    }
}

static void drawTopHud(void) {
    setOpaqueMode();
    for (int i = 0; i < 2; i++) {
        const Fighter *f = &g_game.fighters[i];
        float cx = 198.0f + i * 33.0f;
        float cy = 16.0f;

        if (f->hitstunTimer > 12) {
            cx += (fxRand() % 3) - 1;
            cy += (fxRand() % 3) - 1;
        }

        int cSegs = 10;
        for (int s = 0; s < cSegs; s++) {
            float a0 = (s * 36.0f) * 3.14159f / 180.0f;
            float a1 = ((s + 1) * 36.0f) * 3.14159f / 180.0f;
            drawTriRaw(cx, cy, cx + cosf(a0) * 11.0f, cy + sinf(a0) * 11.0f,
                       cx + cosf(a1) * 11.0f, cy + sinf(a1) * 11.0f, RGB15(4, 6, 12));
            drawTriRaw(cx, cy, cx + cosf(a0) * 9.5f, cy + sinf(a0) * 9.5f,
                       cx + cosf(a1) * 9.5f, cy + sinf(a1) * 9.5f,
                       (i == 0) ? RGB15(8, 18, 28) : RGB15(26, 10, 8));
        }

        // Ritratto ravvicinato testa/busto dallo sprite 64x64 POSE_IDLE (UV 14..48, 5..39)
        const float k = (float)CHAR_TEX_SIZE / 64.0f;
        drawTexturedQuadRaw(texLegendPose[f->legend][POSE_IDLE], cx - 8.5f, cy - 8.5f, 17.0f, 17.0f,
                            14.0f * k, 5.0f * k, 48.0f * k, 39.0f * k, RGB15(31, 31, 31));

        drawPortraitDamageArc(cx, cy, 10.5f, 14.5f, getDamageColor(f->damage));

        int shownStocks = (f->stocks > 5) ? 5 : f->stocks;
        for (int s = 0; s < shownStocks; s++) {
            drawQuadRaw(cx - 12.0f + s * 4.5f, cy + 9.0f, 3.5f, 3.5f, RGB15(31, 31, 31));
        }
    }
}

static void updateFrameShake(void) {
    g_shakeX = 0.0f;
    g_shakeY = 0.0f;
    if (g_game.screenShakeTimer > 0 && g_game.screenShakeMag > 0.0f) {
        float mag = g_game.screenShakeMag;
        g_shakeX = floorf(((fxRand() % 201) / 100.0f - 1.0f) * mag + 0.5f);
        g_shakeY = floorf(((fxRand() % 201) / 100.0f - 1.0f) * mag + 0.5f);
    }
}

static void renderTopScreen(void) {
    g_zOrder = 0;
    g_alphaPolyId = 1;
    updateFrameShake();

    if (g_game.state == STATE_PLAYING || g_game.state == STATE_COUNTDOWN ||
        g_game.state == STATE_PAUSED || g_game.state == STATE_GAMEOVER) {
        drawStageBackground(g_game.stage);

        if (g_game.pickup.active) {
            float pulse = sinf(g_game.pickup.bobTimer) * 1.5f;
            drawWorldTex(texWeaponOrb, g_game.pickup.x - 10.0f, g_game.pickup.y - 12.0f + pulse * 0.3f,
                         20.0f, 20.0f, 0, 0, 32, 32, RGB15(31, 31, 31));
        }

        for (int i = 0; i < MAX_THROWN; i++) {
            if (g_game.thrown[i].active) {
                drawRotatedWeapon(texLegendWeapon[g_game.thrown[i].legend],
                                  g_game.thrown[i].x, g_game.thrown[i].y,
                                  9.0f, 5.0f, 4.5f, g_game.thrown[i].angle * 57.3f, 1, RGB15(31, 31, 31));
            }
        }

        drawFighter(&g_game.fighters[0]);
        drawFighter(&g_game.fighters[1]);

        for (int i = 0; i < MAX_PARTICLES; i++) {
            const Particle *p = &g_game.particles[i];
            if (p->active) {
                drawWorldRect(p->x, p->y, p->size, p->size, p->color);
            }
        }

        if (g_game.koBeam.active) {
            float beamW = (float)(g_game.koBeam.timer * 2);
            setAlphaMode(22);
            drawQuadRaw(g_game.koBeam.x - beamW * 0.5f, 0, beamW, 192, g_game.koBeam.color);
            setOpaqueMode();
        }

        drawTopHud();
    } else {
        drawStageBackground(g_game.stage);

        if (g_game.state == STATE_CHAR_SELECT ||
            (g_game.state == STATE_NET_LOBBY && netLobbyShowsCharacters())) {
            Fighter preview1 = {0};
            preview1.id = 0;
            preview1.legend = (LegendId)g_game.p1SelectCursor;
            preview1.x = 74.0f; preview1.y = 124.0f;
            preview1.w = FIGHTER_W; preview1.h = FIGHTER_H;
            preview1.facing = 1; preview1.hasWeapon = true; preview1.onGround = true;
            drawFighter(&preview1);

            Fighter preview2 = {0};
            preview2.id = 1;
            preview2.legend = (LegendId)g_game.p2SelectCursor;
            preview2.x = 168.0f; preview2.y = 124.0f;
            preview2.w = FIGHTER_W; preview2.h = FIGHTER_H;
            preview2.facing = -1; preview2.hasWeapon = true; preview2.onGround = true;
            drawFighter(&preview2);
        }
    }

    // Ordinamento manuale: i poligoni traslucidi restano nell'ordine di disegno
    // invece di essere riordinati per Y dall'hardware.
    glFlush(GL_TRANS_MANUALSORT);
}

static const char* getDamageColorAnsi(int dmg) {
    if (dmg >= 140) return "\x1b[31m";
    if (dmg >= 90)  return "\x1b[33m";
    if (dmg >= 45)  return "\x1b[36m";
    return "\x1b[37m";
}

// --- Schermo inferiore senza sfarfallio ---------------------------------------
// Prima la console veniva cancellata e ristampata a OGNI frame mentre lo schermo
// veniva disegnato: per parte del frame si vedeva lo schermo vuoto (sfarfallio).
// Ora il testo viene composto in un buffer e copiato sulla console solo quando
// cambia, subito dopo il VBlank.
static int  g_uiFrame = 0;
static char g_hudBuf[2048];
static char g_hudPrev[2048];
static int  g_hudLen = 0;
static bool g_hudDirty = true;

static void hudPrintf(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
static void hudPrintf(const char *fmt, ...) {
    if (g_hudLen >= (int)sizeof(g_hudBuf) - 1) return;
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(g_hudBuf + g_hudLen, sizeof(g_hudBuf) - g_hudLen, fmt, ap);
    va_end(ap);
    if (n > 0) {
        g_hudLen += n;
        if (g_hudLen > (int)sizeof(g_hudBuf) - 1) g_hudLen = sizeof(g_hudBuf) - 1;
    }
}

static void renderBottomHud(void) {
    g_hudLen = 0;
    g_hudBuf[0] = '\0';
    hudPrintf("\x1b[2J");

    if (g_game.state == STATE_TITLE) {
        hudPrintf("\x1b[3;6H\x1b[33m====================\x1b[39m");
        hudPrintf("\x1b[4;7H\x1b[36mB R A W L   D S\x1b[39m");
        hudPrintf("\x1b[5;6H\x1b[33m====================\x1b[39m");
        hudPrintf("\x1b[7;5HValhalla Platform Fighter");

        const char *items[5] = {
            "1P vs CPU (Sfida Bot)",
            "2P Stesso DS (Locale)",
            "Allenamento (Combo)",
            "1v1 Wi-Fi (2 DS)",
            g_game.soundEnabled ? "Audio PCM: ATTIVO" : "Audio PCM: MUTO"
        };

        for (int i = 0; i < 5; i++) {
            if (g_game.menuCursor == i) {
                hudPrintf("\x1b[%d;4H\x1b[33m> %s <\x1b[39m", 9 + i * 2, items[i]);
            } else {
                hudPrintf("\x1b[%d;6H%s", 9 + i * 2, items[i]);
            }
        }
        hudPrintf("\x1b[21;3H\x1b[32mPremi A o tocca una voce\x1b[39m");

    } else if (g_game.state == STATE_MODE_SELECT) {
        hudPrintf("\x1b[3;5H\x1b[36mIMPOSTAZIONI PARTITA\x1b[39m");
        const char *diffNames[3] = { "FACILE", "NORMALE", "DIFFICILE" };
        hudPrintf("\x1b[7;3H%s Difficolta CPU: \x1b[33m<%s>\x1b[39m",
                (g_game.menuCursor == 0) ? ">" : " ", diffNames[g_game.difficulty]);
        hudPrintf("\x1b[10;3H%s Vite (Stocks):   \x1b[33m< %d >\x1b[39m",
                (g_game.menuCursor == 1) ? ">" : " ", g_game.startingStocks);
        hudPrintf("\x1b[14;6H%s \x1b[32mCONTINUA (A)\x1b[39m",
                (g_game.menuCursor == 2) ? ">" : " ");
        hudPrintf("\x1b[20;4HSinistra/Destra: Cambia");
        hudPrintf("\x1b[21;4HB: Indietro | A: Conferma");

    } else if (g_game.state == STATE_CHAR_SELECT) {
        hudPrintf("\x1b[1;5H\x1b[33mSCEGLI LA TUA LEGGENDA\x1b[39m");
        const LegendInfo *l1 = &LEGENDS[g_game.p1SelectCursor];
        const LegendInfo *l2 = &LEGENDS[g_game.p2SelectCursor];

        hudPrintf("\x1b[4;2H\x1b[36m[P1]\x1b[39m %s %s", l1->name, g_game.p1Ready ? "\x1b[32m(PRONTO)\x1b[39m" : "");
        hudPrintf("\x1b[5;2HArma: %s", l1->weaponName);
        hudPrintf("\x1b[6;2HATK:%d DEX:%d DEF:%d SPD:%d", l1->atk, l1->dex, l1->def, l1->spd);

        hudPrintf("\x1b[9;2H\x1b[31m[%s]\x1b[39m %s %s",
                (g_game.mode == MODE_2P_LOCAL) ? "P2" : "CPU",
                l2->name, g_game.p2Ready ? "\x1b[32m(PRONTO)\x1b[39m" : "");
        hudPrintf("\x1b[10;2HArma: %s", l2->weaponName);
        hudPrintf("\x1b[11;2HATK:%d DEX:%d DEF:%d SPD:%d", l2->atk, l2->dex, l2->def, l2->spd);

        hudPrintf("\x1b[15;2H\x1b[33mArena: VALHOLM (Predef.)\x1b[39m");
        hudPrintf("\x1b[17;2H[ P1: %s ]   [ P2: %s ]", l1->name, l2->name);
        hudPrintf("\x1b[20;2HSinistra/Destra: Cambia");
        hudPrintf("\x1b[21;2HA: Conferma | START: Gioca!");

    } else if (g_game.state == STATE_STAGE_SELECT) {
        hudPrintf("\x1b[3;7H\x1b[36mSCEGLI L'ARENA\x1b[39m");
        for (int i = 0; i < STAGE_COUNT; i++) {
            if (g_game.stage == (StageId)i) {
                hudPrintf("\x1b[%d;3H\x1b[33m> %s\x1b[39m", 7 + i * 3, STAGES[i].name);
                hudPrintf("\x1b[%d;5H%s", 8 + i * 3, STAGES[i].subtitle);
            } else {
                hudPrintf("\x1b[%d;5H%s", 7 + i * 3, STAGES[i].name);
            }
        }
        hudPrintf("\x1b[20;3HSu/Giu: Scegli | A: INIZIA!");

    } else if (g_game.state == STATE_PLAYING || g_game.state == STATE_COUNTDOWN) {
        const Fighter *p1 = &g_game.fighters[0];
        const Fighter *p2 = &g_game.fighters[1];
        const LegendInfo *l1 = &LEGENDS[p1->legend];
        const LegendInfo *l2 = &LEGENDS[p2->legend];

        int secs = g_game.matchTimer / 60;
        hudPrintf("\x1b[1;2H\x1b[33m%s\x1b[39m  |  Tempo: %02d:%02d",
                STAGES[g_game.stage].name, secs / 60, secs % 60);

        hudPrintf("\x1b[4;2H\x1b[36mP1: %s\x1b[39m", l1->name);
        hudPrintf("\x1b[5;2HVite: %d  | Arma: %s", p1->stocks, p1->hasWeapon ? "\x1b[32mSI\x1b[39m" : "No");
        hudPrintf("\x1b[6;2HDanno: %s%3d%%\x1b[39m", getDamageColorAnsi(p1->damage), p1->damage);

        hudPrintf("\x1b[4;18H\x1b[31m%s: %s\x1b[39m", p2->isCpu ? "CPU" : "P2", l2->name);
        hudPrintf("\x1b[5;18HVite: %d | Arma:%s", p2->stocks, p2->hasWeapon ? "\x1b[32mSI\x1b[39m" : "No");
        hudPrintf("\x1b[6;18HDanno: %s%3d%%\x1b[39m", getDamageColorAnsi(p2->damage), p2->damage);

        {
            int me = (g_game.mode == MODE_NET) ? netLocalIndex() : 0;
            const Fighter *mf = &g_game.fighters[me];
            if (mf->currentAttack > ATK_NONE && mf->currentAttack <= ATK_MOVE_COUNT) {
                hudPrintf("\x1b[20;2HMossa: \x1b[36m%-16s\x1b[39m", MOVES[mf->currentAttack - 1].name);
            }
        }

        if (g_game.state == STATE_COUNTDOWN) {
            int count = (g_game.countdownTimer / 50) + 1;
            hudPrintf("\x1b[11;10H\x1b[33m>>> %d <<<\x1b[39m", count);
        } else if (g_game.mode == MODE_2P_LOCAL) {
            hudPrintf("\x1b[10;2H\x1b[33m--- COMANDI 2P STESSO DS ---\x1b[39m");
            hudPrintf("\x1b[12;2HP1: Croce + L(Atk) + R(Dodge)");
            hudPrintf("\x1b[13;2HP2: Y/A/X/B Muovi + Touch Atk");
            hudPrintf("\x1b[16;3H\x1b[36m[TOCCA SX: P2 LIGHT]\x1b[39m");
            hudPrintf("\x1b[18;3H\x1b[33m[TOCCA DX: P2 HEAVY]\x1b[39m");
        } else {
            if (g_game.mode == MODE_NET) {
                hudPrintf("\x1b[8;2H\x1b[32mONLINE: sei %s\x1b[39m", netIsHost() ? "P1 (host)" : "P2 (ospite)");
                if (netStallFrames() > 20) hudPrintf("\x1b[8;22H\x1b[31mattesa...\x1b[39m");
            }
            hudPrintf("\x1b[10;2H\x1b[33m--- COMANDI ---\x1b[39m");
            hudPrintf("\x1b[11;2HCroce: Muovi / Bordo: Aggrappa");
            hudPrintf("\x1b[12;2HB: Salto  Giu+B: Scendi piatt.");
            hudPrintf("\x1b[13;2HY + Dir: Attacco Leggero");
            hudPrintf("\x1b[14;2HX + Dir: Attacco Pesante");
            hudPrintf("\x1b[15;2H Dir = 8 direzioni + neutro,");
            hudPrintf("\x1b[16;2H mosse diverse a terra/in aria");
            hudPrintf("\x1b[17;2HA: Prendi/Lancia | R/L: Schiva");
            if (g_game.mode == MODE_TRAINING) {
                hudPrintf("\x1b[19;2H\x1b[32mSELECT: Reset Danni & Arma\x1b[39m");
            }
        }
        if (g_game.mode == MODE_NET) hudPrintf("\x1b[22;3H[SELECT+START: ABBANDONA]");
        else hudPrintf("\x1b[22;7H[START: PAUSA]");

    } else if (g_game.state == STATE_NET_LOBBY) {
        NetPhase ph = netGetPhase();
        hudPrintf("\x1b[1;6H\x1b[36m1v1 Wi-Fi tra due DS\x1b[39m");
        hudPrintf("\x1b[3;2HIP: %s", netLocalIp());
        hudPrintf("\x1b[5;2H\x1b[33m%s\x1b[39m", netStatusText());

        if (ph == NETPH_CONNECTING) {
            const char *dots[4] = { "", ".", "..", "..." };
            hudPrintf("\x1b[8;2HUso le impostazioni Wi-Fi%s", dots[(g_uiFrame / 20) % 4]);
            hudPrintf("\x1b[9;2Hsalvate nel DS (Nintendo WFC).");
            hudPrintf("\x1b[12;2HI due DS devono usare lo");
            hudPrintf("\x1b[13;2HSTESSO access point / hotspot.");
            hudPrintf("\x1b[21;2HB: Annulla");
        } else if (ph == NETPH_CHOOSE) {
            hudPrintf("\x1b[9;4H%s Ospita partita", (g_game.menuCursor == 0) ? "\x1b[33m>" : " ");
            hudPrintf("\x1b[39m\x1b[11;4H%s Cerca partita", (g_game.menuCursor == 1) ? "\x1b[33m>" : " ");
            hudPrintf("\x1b[39m\x1b[15;2HUn DS ospita, l'altro cerca.");
            hudPrintf("\x1b[16;2HStessa ROM su entrambi i DS.");
            hudPrintf("\x1b[21;2HA: Conferma | B: Esci");
        } else if (ph == NETPH_HOSTING || ph == NETPH_SEARCHING) {
            const char *spin = "|/-\\";
            hudPrintf("\x1b[10;14H%c", spin[(g_uiFrame / 6) % 4]);
            hudPrintf("\x1b[13;2H%s", ph == NETPH_HOSTING ? "Sull'altro DS scegli" : "Sull'altro DS scegli");
            hudPrintf("\x1b[14;2H%s", ph == NETPH_HOSTING ? "\"Cerca partita\"." : "\"Ospita partita\".");
            hudPrintf("\x1b[21;2HB: Indietro");
        } else if (ph == NETPH_CHARSEL) {
            int me = netLocalIndex();
            const LegendInfo *l1 = &LEGENDS[g_game.p1SelectCursor];
            const LegendInfo *l2 = &LEGENDS[g_game.p2SelectCursor];
            hudPrintf("\x1b[7;2H\x1b[36mP1%s\x1b[39m %s %s", me == 0 ? " (tu)" : "", l1->name,
                      g_game.p1Ready ? "\x1b[32mPRONTO\x1b[39m" : "");
            hudPrintf("\x1b[8;2HArma: %s", l1->weaponName);
            hudPrintf("\x1b[10;2H\x1b[31mP2%s\x1b[39m %s %s", me == 1 ? " (tu)" : "", l2->name,
                      g_game.p2Ready ? "\x1b[32mPRONTO\x1b[39m" : "");
            hudPrintf("\x1b[11;2HArma: %s", l2->weaponName);
            hudPrintf("\x1b[13;2HVite: %d %s", g_game.startingStocks, netIsHost() ? "(Su/Giu' per cambiare)" : "(scelte dall'host)");
            hudPrintf("\x1b[18;2HSinistra/Destra: Leggenda");
            hudPrintf("\x1b[19;2HA: Pronto | B: Annulla/Esci");
            hudPrintf("\x1b[20;2HLa partita parte quando");
            hudPrintf("\x1b[21;2Hentrambi sono pronti.");
        } else if (ph == NETPH_FAILED) {
            hudPrintf("\x1b[10;2HControlla che entrambi i DS");
            hudPrintf("\x1b[11;2Hsiano sulla stessa rete e che");
            hudPrintf("\x1b[12;2Hl'access point non isoli i");
            hudPrintf("\x1b[13;2Hdispositivi (AP isolation).");
            hudPrintf("\x1b[21;2HA/B: Torna al menu");
        }

    } else if (g_game.state == STATE_PAUSED) {
        hudPrintf("\x1b[5;9H\x1b[33m== PAUSA ==\x1b[39m");
        const char *pItems[3] = { "Riprendi Partita", "Ricomincia Match", "Torna al Menu" };
        for (int i = 0; i < 3; i++) {
            hudPrintf("\x1b[%d;6H%s %s", 9 + i * 2, (g_game.menuCursor == i) ? ">" : " ", pItems[i]);
        }

    } else if (g_game.state == STATE_GAMEOVER) {
        hudPrintf("\x1b[3;6H\x1b[33m====================\x1b[39m");
        if (g_game.winnerId == 0) {
            hudPrintf("\x1b[4;6H\x1b[36mVITTORIA GIOCATORE 1!\x1b[39m");
        } else {
            hudPrintf("\x1b[4;6H\x1b[31mVITTORIA %s!\x1b[39m",
                    g_game.fighters[1].isCpu ? "DELLA CPU" : "GIOCATORE 2");
        }
        hudPrintf("\x1b[5;6H\x1b[33m====================\x1b[39m");

        hudPrintf("\x1b[8;3HP1 (%s)  - KO: %d | Danni: %d",
                LEGENDS[g_game.fighters[0].legend].name,
                g_game.fighters[0].kos, g_game.fighters[0].totalDamageDealt);

        hudPrintf("\x1b[10;3HP2 (%s)  - KO: %d | Danni: %d",
                LEGENDS[g_game.fighters[1].legend].name,
                g_game.fighters[1].kos, g_game.fighters[1].totalDamageDealt);

        if (g_game.mode == MODE_NET) {
            hudPrintf("\x1b[15;3HA: torna alla scelta leggende");
            hudPrintf("\x1b[17;3HSELECT+START: esci dall'online");
        } else {
            hudPrintf("\x1b[15;6H%s Rivincita", (g_game.menuCursor == 0) ? ">" : " ");
            hudPrintf("\x1b[17;6H%s Menu Principale", (g_game.menuCursor == 1) ? ">" : " ");
        }
    }

    if (strcmp(g_hudBuf, g_hudPrev) != 0) {
        memcpy(g_hudPrev, g_hudBuf, g_hudLen + 1);
        g_hudDirty = true;
    }
}

void renderFrame(void) {
    g_uiFrame++;
    renderTopScreen();
    renderBottomHud();
}

// Da chiamare subito dopo swiWaitForVBlank(): aggiorna la console solo se il testo e' cambiato.
void renderPresentBottom(void) {
    if (!g_hudDirty) return;
    g_hudDirty = false;
    fputs(g_hudPrev, stdout);
    fflush(stdout);
}
