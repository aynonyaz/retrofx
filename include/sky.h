#ifndef _SKY_
#define _SKY_

#include "instance.h"
#include <raylib.h>

typedef struct Sky {
    Instance instance;

    bool CelestialBodiesShown;
    char *SkyboxBk;
    char *SkyboxDn;
    char *SkyboxFt;
    char *SkyboxLf;
    char *SkyboxRt;
    char *SkyboxUp;
    char *MoonTextureId;
    char *SunTextureId;
    float MoonAngularSize;
    float SunAngularSize;
    int StarCount;

    Texture2D textures[8];
    char *loadedTextureIds[8];
} Sky;

Sky *Sky_new(const char *className, Instance *parent);
void Sky_draw(Sky *this, Camera camera, Vector3 cameraPosition, Vector3 sunDirection, float daylight);

#endif
