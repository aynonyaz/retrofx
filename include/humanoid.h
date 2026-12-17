#ifndef _HUMANOID_
#define _HUMANOID_

#include "instance.h"
#include "basepart.h"

typedef struct Humanoid {
    Instance instance;

    float WalkSpeed;
    float JumpPower;
    float Health;
    Vector3 MoveDirection;
    bool Grounded;
    bool JumpRequested;
    bool didBakeText;
    Texture2D bakedText;
} Humanoid;

Humanoid *Humanoid_new(const char *className, Instance *parent);
void serialize_Humanoid(Humanoid *humanoid, SerializeInstance *inst);

BasePart *Humanoid_GetRootPart(Humanoid *humanoid);
void Humanoid_SetMoveDirection(Humanoid *humanoid, Vector3 direction);
void Humanoid_RequestJump(Humanoid *humanoid);
void Humanoid_Update(Humanoid *humanoid);
void Humanoid_TranslateAssembly(Humanoid *humanoid, Vector3 delta);
void Humanoid_Draw(Humanoid *humanoid);

#endif

