#ifndef PHYSICS_H
#define PHYSICS_H

#include "game.h"

void initMatch(void);
void resetFighter(Fighter *f, float spawnX, float spawnY);
void spawnParticles(float x, float y, int count, u16 color, float speedScale);
void triggerScreenShake(int frames, float magnitude);
void queueFighterAction(Fighter *f, BufferedAction act, bool up, bool down, bool left, bool right);
void performJump(Fighter *f);
void startAttack(Fighter *f, bool isHeavy, bool upHeld, bool downHeld, bool leftHeld, bool rightHeld);
void performDodge(Fighter *f, int dirX, int dirY);
void handleWeaponAction(Fighter *f);
void releaseLedge(Fighter *f, bool climbOntoStage);
void updateMatchPhysics(void);

#endif // PHYSICS_H
