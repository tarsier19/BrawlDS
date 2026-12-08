#ifndef SOUND_H
#define SOUND_H

#include <stdbool.h>

typedef enum {
    SFX_MENU_MOVE,
    SFX_MENU_SELECT,
    SFX_JUMP,
    SFX_LIGHT_ATK,
    SFX_SIG_ATK,
    SFX_HIT_LIGHT,
    SFX_HIT_HEAVY,
    SFX_DODGE,
    SFX_PICKUP,
    SFX_THROW,
    SFX_KO,
    SFX_COUNTDOWN,
    SFX_LEDGE_GRAB
} SfxType;

void soundInitSystem(void);
void playSfx(SfxType type);
void updateSoundSystem(void);

#endif // SOUND_H
