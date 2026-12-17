#include "sky.h"
#include "datamodel.h"
#include "serviceprovider.h"
#include "texturecontentprovider.h"
#include "serialize.h"
#include <math.h>
#include <rlgl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define SKYBOX_HALF_SIZE 750.0f
#define SKY_STAR_DISTANCE 710.0f
#define SKY_BODY_DISTANCE 700.0f
#define SKY_MAX_STARS 6000

enum {
    SKYBOX_BACK,
    SKYBOX_DOWN,
    SKYBOX_FRONT,
    SKYBOX_LEFT,
    SKYBOX_RIGHT,
    SKYBOX_UP,
    SKY_MOON,
    SKY_SUN
};

static const char *sky_texture_id(Sky *sky, int index)
{
    switch (index)
    {
        case SKYBOX_BACK: return sky->SkyboxBk;
        case SKYBOX_DOWN: return sky->SkyboxDn;
        case SKYBOX_FRONT: return sky->SkyboxFt;
        case SKYBOX_LEFT: return sky->SkyboxLf;
        case SKYBOX_RIGHT: return sky->SkyboxRt;
        case SKYBOX_UP: return sky->SkyboxUp;
        case SKY_MOON: return sky->MoonTextureId;
        case SKY_SUN: return sky->SunTextureId;
        default: return NULL;
    }
}

static char *duplicate_string(const char *string)
{
    if (!string) return NULL;
    size_t length = strlen(string) + 1;
    char *copy = malloc(length);
    if (copy) memcpy(copy, string, length);
    return copy;
}

static Texture2D load_sky_texture(Sky *sky, int index)
{
    const char *content = sky_texture_id(sky, index);
    if (!content) content = "";

    if (sky->loadedTextureIds[index] && !strcmp(sky->loadedTextureIds[index], content))
    {
        return sky->textures[index];
    }

    if (IsTextureValid(sky->textures[index])) UnloadTexture(sky->textures[index]);
    sky->textures[index] = (Texture2D){0};
    free(sky->loadedTextureIds[index]);
    sky->loadedTextureIds[index] = duplicate_string(content);

    if (!content[0]) return sky->textures[index];

    TextureContentProvider *provider = (TextureContentProvider*)ServiceProvider_GetService(
        GetDataModel(), "TextureContentProvider");
    if (!provider) return sky->textures[index];

    sky->textures[index] = TextureContentProvider_LoadTextureAsset(provider, content);
    return sky->textures[index];
}

static void draw_skybox_face(Texture2D texture, Vector3 cameraPosition, const Vector3 corners[4])
{
    if (!IsTextureValid(texture)) return;

    rlSetTexture(texture.id);
    rlBegin(RL_QUADS);
        rlColor4ub(255, 255, 255, 255);
        rlTexCoord2f(0.0f, 1.0f);
        rlVertex3f(cameraPosition.x + corners[0].x, cameraPosition.y + corners[0].y, cameraPosition.z + corners[0].z);
        rlTexCoord2f(1.0f, 1.0f);
        rlVertex3f(cameraPosition.x + corners[1].x, cameraPosition.y + corners[1].y, cameraPosition.z + corners[1].z);
        rlTexCoord2f(1.0f, 0.0f);
        rlVertex3f(cameraPosition.x + corners[2].x, cameraPosition.y + corners[2].y, cameraPosition.z + corners[2].z);
        rlTexCoord2f(0.0f, 0.0f);
        rlVertex3f(cameraPosition.x + corners[3].x, cameraPosition.y + corners[3].y, cameraPosition.z + corners[3].z);
    rlEnd();
    rlSetTexture(0);
}

static void draw_stars(int starCount, float daylight, Vector3 cameraPosition)
{
    float visibility = 1.0f - daylight;
    if (starCount <= 0 || visibility < 0.02f) return;

    if (starCount > SKY_MAX_STARS) starCount = SKY_MAX_STARS;
    unsigned int randomState = 0x4f1bbcddu;
    unsigned char alpha = (unsigned char)(visibility * 255.0f);

    rlBegin(RL_LINES);
    rlColor4ub(220, 228, 255, alpha);
    for (int i = 0; i < starCount; i++)
    {
        randomState = randomState * 1664525u + 1013904223u;
        float height = (float)(randomState >> 8) / 16777215.0f;
        randomState = randomState * 1664525u + 1013904223u;
        float angle = (float)(randomState >> 8) / 16777215.0f * 2.0f * PI;
        float horizontal = sqrtf(1.0f - height * height);
        float x = cameraPosition.x + horizontal * cosf(angle) * SKY_STAR_DISTANCE;
        float y = cameraPosition.y + height * SKY_STAR_DISTANCE;
        float z = cameraPosition.z + horizontal * sinf(angle) * SKY_STAR_DISTANCE;
        rlVertex3f(x - 0.7f, y, z);
        rlVertex3f(x + 0.7f, y, z);
        rlVertex3f(x, y - 0.7f, z);
        rlVertex3f(x, y + 0.7f, z);
    }
    rlEnd();
}

static void draw_celestial_body(Camera camera, Texture2D texture, Vector3 position, float angularSize, Color color)
{
    if (!isfinite(angularSize)) angularSize = 11.0f;
    if (angularSize < 0.1f) angularSize = 0.1f;
    if (angularSize > 45.0f) angularSize = 45.0f;
    float size = SKY_BODY_DISTANCE * tanf(angularSize * DEG2RAD * 0.5f) * 2.0f;
    if (size < 1.0f) size = 1.0f;
    if (size > 160.0f) size = 160.0f;

    if (IsTextureValid(texture))
    {
        DrawBillboard(camera, texture, position, size, color);
    }
    else
    {
        DrawSphere(position, size * 0.5f, color);
    }
}

Sky *Sky_new(const char *className, Instance *parent)
{
    Sky *newInst = (Sky*)Instance_new(className, parent);

    newInst->instance.DataCost = sizeof(Sky);
    newInst = realloc(newInst, sizeof(Sky));
    newInst->instance.Name = "Sky";
    newInst->CelestialBodiesShown = true;
    newInst->SkyboxBk = NULL;
    newInst->SkyboxDn = NULL;
    newInst->SkyboxFt = NULL;
    newInst->SkyboxLf = NULL;
    newInst->SkyboxRt = NULL;
    newInst->SkyboxUp = NULL;
    newInst->MoonTextureId = NULL;
    newInst->SunTextureId = NULL;
    newInst->MoonAngularSize = 11.0f;
    newInst->SunAngularSize = 11.0f;
    newInst->StarCount = 3000;
    memset(newInst->textures, 0, sizeof(newInst->textures));
    memset(newInst->loadedTextureIds, 0, sizeof(newInst->loadedTextureIds));

    if (parent) Instance_SetParent(newInst, parent);

    return newInst;
}

void Sky_draw(Sky *this, Camera camera, Vector3 cameraPosition, Vector3 sunDirection, float daylight)
{
    const Vector3 skyboxFaces[6][4] = {
        {{-SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE}, {-SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE}, {SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE}, {SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE}},
        {{-SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE}, {SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE}, {SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE}, {-SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE}},
        {{-SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE}, {SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE}, {SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE}, {-SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE}},
        {{-SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE}, {-SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE}, {-SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE}, {-SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE}},
        {{SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE}, {SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE}, {SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE}, {SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE}},
        {{-SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE}, {SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE, -SKYBOX_HALF_SIZE}, {SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE}, {-SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE, SKYBOX_HALF_SIZE}}
    };

    Texture2D textures[8] = {0};
    if (this)
    {
        for (int i = 0; i < 8; i++) textures[i] = load_sky_texture(this, i);
    }

    rlDisableBackfaceCulling();
    for (int i = 0; i < 6; i++)
    {
        draw_skybox_face(textures[i], cameraPosition, skyboxFaces[i]);
    }
    rlEnableBackfaceCulling();

    int starCount = this ? this->StarCount : 1500;
    draw_stars(starCount, daylight, cameraPosition);

    bool celestialBodiesShown = !this || this->CelestialBodiesShown;
    if (!celestialBodiesShown) return;

    Vector3 moonDirection = (Vector3){-sunDirection.x, -sunDirection.y, -sunDirection.z};
    float sunSize = this ? this->SunAngularSize : 11.0f;
    float moonSize = this ? this->MoonAngularSize : 11.0f;

    if (sunDirection.y > -0.02f)
    {
        Vector3 position = {
            cameraPosition.x + sunDirection.x * SKY_BODY_DISTANCE,
            cameraPosition.y + sunDirection.y * SKY_BODY_DISTANCE,
            cameraPosition.z + sunDirection.z * SKY_BODY_DISTANCE
        };
        draw_celestial_body(camera, textures[SKY_SUN], position, sunSize, (Color){255, 238, 185, 255});
    }

    if (moonDirection.y > -0.02f)
    {
        Vector3 position = {
            cameraPosition.x + moonDirection.x * SKY_BODY_DISTANCE,
            cameraPosition.y + moonDirection.y * SKY_BODY_DISTANCE,
            cameraPosition.z + moonDirection.z * SKY_BODY_DISTANCE
        };
        draw_celestial_body(camera, textures[SKY_MOON], position, moonSize, (Color){218, 226, 244, 255});
    }
}

void serialize_Sky(Sky *sky, SerializeInstance *inst)
{
    serialize_Instance(sky, inst);
    serialize_atomic(bool, sky, CelestialBodiesShown);
    serialize_atomic(string, sky, SkyboxBk);
    serialize_atomic(string, sky, SkyboxDn);
    serialize_atomic(string, sky, SkyboxFt);
    serialize_atomic(string, sky, SkyboxLf);
    serialize_atomic(string, sky, SkyboxRt);
    serialize_atomic(string, sky, SkyboxUp);
    serialize_atomic(string, sky, MoonTextureId);
    serialize_atomic(string, sky, SunTextureId);
    serialize_atomic(float, sky, MoonAngularSize);
    serialize_atomic(float, sky, SunAngularSize);
    serialize_atomic(int, sky, StarCount);
}
