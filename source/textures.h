#ifndef TEXTURES_H
#define TEXTURES_H

#include <nds.h>
#include "game.h"

typedef enum {
    POSE_IDLE = 0,
    POSE_RUN1 = 1,
    POSE_RUN2 = 2,
    POSE_AIR  = 3,
    POSE_LEDGE = 4,
    POSE_ATTACK = 5,
    POSE_COUNT = 6
} FighterPose;

// Gli sprite sorgente sono 64x64 (armi 32x64): vengono ombreggiati in alta risoluzione
// e poi ridotti con filtro a media 2x2, cosi' a schermo (~28 px) restano nitidi e senza
// pixel "saltati" dal campionamento nearest-neighbour del DS.
#define CHAR_TEX_SIZE     32
#define WEAPON_TEX_W      16
#define WEAPON_TEX_H      32
#define SPRITE_WORLD_SIZE 28.0f

extern int texLegendPose[LEGEND_COUNT][POSE_COUNT];
extern int texLegendWeapon[LEGEND_COUNT];
extern int texStageTile[STAGE_COUNT];
extern int texSoftPlatform;
extern int texCloud;
extern int texWeaponOrb;

void texturesInitAll(void);

#endif // TEXTURES_H
