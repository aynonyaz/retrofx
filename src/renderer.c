#include "renderer.h"
#include <raylib.h>
#include <rlgl.h>
#include <math.h>
#include <stdlib.h>

#include "meshcontentprovider.h"
#include "texturecontentprovider.h"
#include "datamodel.h"

static struct {
    RenderObject3D *objs;
    int objCount;
    int objCapacity;
    MeshContentProvider *mcp;
    TextureContentProvider *texCont;
    Material blankMaterial;
    float lightScale;
    int tilePositionLoc;
    int tileBlendPositionLoc;
    int tileBlendLoc;
    Vector2 cachedTilePosition;
    Vector2 cachedBlendPosition;
    float cachedBlend;
    bool tileUniformsValid;
    bool tilingAvailable;
} renderer;

void InitRenderer()
{
    renderer.objCount = 0;
    renderer.objs = NULL;
    renderer.objCapacity = 0;
    renderer.mcp = ServiceProvider_GetService(GetDataModel(), "MeshContentProvider");
    renderer.texCont = ServiceProvider_GetService(GetDataModel(), "TextureContentProvider");
    renderer.blankMaterial = LoadMaterialDefault();
    renderer.lightScale = 1.0f;
    renderer.tilePositionLoc = -1;
    renderer.tileBlendPositionLoc = -1;
    renderer.tileBlendLoc = -1;
    renderer.tileUniformsValid = false;
    renderer.tilingAvailable = false;
    if (renderer.texCont && renderer.texCont->tilingShader.id > 0)
    {
        renderer.tilePositionLoc = GetShaderLocation(renderer.texCont->tilingShader, "tilePosition");
        renderer.tileBlendPositionLoc = GetShaderLocation(renderer.texCont->tilingShader, "tileBlendPosition");
        renderer.tileBlendLoc = GetShaderLocation(renderer.texCont->tilingShader, "tileBlend");
        renderer.tilingAvailable = IsTextureValid(renderer.texCont->studsTexture) &&
            renderer.tilePositionLoc >= 0 &&
            renderer.tileBlendPositionLoc >= 0 &&
            renderer.tileBlendLoc >= 0;
    }

    rlEnableDepthTest();
    rlEnableBackfaceCulling();
    //rlDisableDepthMask();
}

static float clamp_float(float value, float min, float max)
{
    if (!isfinite(value)) return min;
    if (value < min) return min;
    if (value > max) return max;
    return value;
}

static Color rl_from_color3(Color3 col, float transparency, float lightScale)
{
    return (Color){
        (unsigned char)(clamp_float(col.R * lightScale, 0.0f, 1.0f) * 255.0f),
        (unsigned char)(clamp_float(col.G * lightScale, 0.0f, 1.0f) * 255.0f),
        (unsigned char)(clamp_float(col.B * lightScale, 0.0f, 1.0f) * 255.0f),
        (unsigned char)(clamp_float(1.0f - transparency, 0.0f, 1.0f) * 255.0f)
    };
}

static Matrix cf_to_rot_matrix(CFrame cf)
{
    return (Matrix) {
        // Right to Left, Up to Up, Back to Forward
        -cf.R00, cf.R01, -cf.R02, 0.0f,
        -cf.R10, cf.R11, -cf.R12, 0.0f,
        -cf.R20, cf.R21, -cf.R22, 0.0f,
           0.0f,   0.0f,    0.0f, 1.0f };
}

static Matrix cf_to_trans_matrix(CFrame cf)
{
    return MatrixTranslate(cf.X, cf.Y, cf.Z);
}

static Matrix size_to_scale_matrix(Vector3 size)
{
    return MatrixScale(size.x, size.y, size.z);
}

static Matrix cf_size_to_matrix(CFrame cf, Vector3 size)
{
    return MatrixMultiply(MatrixMultiply(size_to_scale_matrix(size), cf_to_rot_matrix(cf)), cf_to_trans_matrix(cf));
}

static Matrix cf_to_matrix(CFrame cf)
{
    return MatrixMultiply(cf_to_rot_matrix(cf), cf_to_trans_matrix(cf));
}

static void setColor(Color3 col, float transparency)
{
    Color c = rl_from_color3(col, transparency, renderer.lightScale);
    rlColor4ub(c.r, c.g, c.b, c.a);
    renderer.blankMaterial.maps[MATERIAL_MAP_DIFFUSE].color = c;
}

static void renderBall(RenderObject3D obj)
{
    DrawMesh(renderer.mcp->ballMesh, renderer.blankMaterial, cf_size_to_matrix(obj.cframe, obj.size));
}

static bool get_surface_atlas_tile(SurfaceType surface, Vector2 *tilePosition, Vector2 *blendPosition, float *blend)
{
    *tilePosition = (Vector2){0.0f, 0.0f};
    *blendPosition = (Vector2){0.0f, 0.0f};
    *blend = 0.0f;

    switch (surface)
    {
        case SurfaceType_Studs:
        case SurfaceType_Bumps:
            tilePosition->y = 0.0f;
            return true;
        case SurfaceType_Weld:
            tilePosition->y = 0.25f;
            return true;
        case SurfaceType_Inlet:
            tilePosition->y = 0.5f;
            return true;
        case SurfaceType_Glue:
            tilePosition->y = 0.75f;
            return true;
        case SurfaceType_Universal:
            tilePosition->y = 0.0f;
            blendPosition->y = 0.5f;
            *blend = 0.5f;
            return true;
        default:
            return false;
    }
}

static void renderBlockFace(
    const Vector3 vertices[4],
    Vector3 normal,
    Color color,
    SurfaceType surface,
    float uRepeat,
    float vRepeat,
    bool *shaderActive)
{
    Vector2 tilePosition, blendPosition;
    float blend;
    bool textured = renderer.tilingAvailable &&
        get_surface_atlas_tile(surface, &tilePosition, &blendPosition, &blend);

    if (textured)
    {
        if (!*shaderActive)
        {
            BeginShaderMode(renderer.texCont->tilingShader);
            rlSetTexture(renderer.texCont->studsTexture.id);
            *shaderActive = true;
        }

        if (!renderer.tileUniformsValid ||
            renderer.cachedTilePosition.x != tilePosition.x ||
            renderer.cachedTilePosition.y != tilePosition.y)
        {
            SetShaderValue(renderer.texCont->tilingShader, renderer.tilePositionLoc,
                &tilePosition, SHADER_UNIFORM_VEC2);
            renderer.cachedTilePosition = tilePosition;
        }
        if (!renderer.tileUniformsValid ||
            renderer.cachedBlendPosition.x != blendPosition.x ||
            renderer.cachedBlendPosition.y != blendPosition.y)
        {
            SetShaderValue(renderer.texCont->tilingShader, renderer.tileBlendPositionLoc,
                &blendPosition, SHADER_UNIFORM_VEC2);
            renderer.cachedBlendPosition = blendPosition;
        }
        if (!renderer.tileUniformsValid || renderer.cachedBlend != blend)
        {
            SetShaderValue(renderer.texCont->tilingShader, renderer.tileBlendLoc,
                &blend, SHADER_UNIFORM_FLOAT);
            renderer.cachedBlend = blend;
        }
        renderer.tileUniformsValid = true;
    }
    else
    {
        if (*shaderActive)
        {
            EndShaderMode();
            *shaderActive = false;
        }
        rlSetTexture(1);
    }

    rlBegin(RL_QUADS);
        rlColor4ub(color.r, color.g, color.b, color.a);
        rlNormal3f(normal.x, normal.y, normal.z);
        if (textured) rlTexCoord2f(0.0f, 0.0f);
        rlVertex3f(vertices[0].x, vertices[0].y, vertices[0].z);
        if (textured) rlTexCoord2f(uRepeat, 0.0f);
        rlVertex3f(vertices[1].x, vertices[1].y, vertices[1].z);
        if (textured) rlTexCoord2f(uRepeat, vRepeat);
        rlVertex3f(vertices[2].x, vertices[2].y, vertices[2].z);
        if (textured) rlTexCoord2f(0.0f, vRepeat);
        rlVertex3f(vertices[3].x, vertices[3].y, vertices[3].z);
    rlEnd();
}

static void renderBlock(RenderObject3D obj)
{
    const float h = 0.5f;
    Color color = rl_from_color3(obj.color, obj.transparency, renderer.lightScale);
    bool shaderActive = false;

    rlPushMatrix();
        rlMultMatrixf(MatrixToFloat(cf_size_to_matrix(obj.cframe, obj.size)));
      
        // Front
        renderBlockFace((Vector3[4]){
            (Vector3){-h, -h, h},
            (Vector3){h, -h, h},
            (Vector3){h, h, h},
            (Vector3){-h, h, h}
        }, (Vector3){0, 0, 1}, color, obj.surfaceTypes[0], obj.size.x / 2.0f, obj.size.y / 32.0f, &shaderActive);

        // Back
        renderBlockFace((Vector3[4]){
            (Vector3){-h, -h, -h},
            (Vector3){-h, h, -h},
            (Vector3){h, h, -h},
            (Vector3){h, -h, -h}
        }, (Vector3){0, 0, -1}, color, obj.surfaceTypes[1], obj.size.x / 2.0f, obj.size.y / 32.0f, &shaderActive);

        // Top
        renderBlockFace((Vector3[4]){
            (Vector3){-h, h, -h},
            (Vector3){-h, h, h},
            (Vector3){h, h, h},
            (Vector3){h, h, -h}
        }, (Vector3){0, 1, 0}, color, obj.surfaceTypes[2], obj.size.x / 2.0f, obj.size.z / 32.0f, &shaderActive);

        // Bottom
        renderBlockFace((Vector3[4]){
            (Vector3){-h, -h, -h},
            (Vector3){h, -h, -h},
            (Vector3){h, -h, h},
            (Vector3){-h, -h, h}
        }, (Vector3){0, -1, 0}, color, obj.surfaceTypes[3], obj.size.x / 2.0f, obj.size.z / 32.0f, &shaderActive);

        // Right
        renderBlockFace((Vector3[4]){
            (Vector3){h, -h, -h},
            (Vector3){h, h, -h},
            (Vector3){h, h, h},
            (Vector3){h, -h, h}
        }, (Vector3){1, 0, 0}, color, obj.surfaceTypes[4], obj.size.z / 2.0f, obj.size.y / 32.0f, &shaderActive);

        // Left
        renderBlockFace((Vector3[4]){
            (Vector3){-h, -h, -h},
            (Vector3){-h, -h, h},
            (Vector3){-h, h, h},
            (Vector3){-h, h, -h}
        }, (Vector3){-1, 0, 0}, color, obj.surfaceTypes[5], obj.size.z / 2.0f, obj.size.y / 32.0f, &shaderActive);

        if (shaderActive)
        {
            EndShaderMode();
            rlSetTexture(1);
        }

    rlPopMatrix();
}

static void renderCylinder(RenderObject3D obj)
{
    CFrame cf = obj.cframe;
    float r00 = cf.R00, r10 = cf.R10, r20 = cf.R20;
    cf.R00 = cf.R01;
    cf.R10 = cf.R11;
    cf.R20 = cf.R21;
    cf.R01 = r00;
    cf.R11 = r10;
    cf.R21 = r20;
    cf.R02 = -cf.R02;
    cf.R12 = -cf.R12;
    cf.R22 = -cf.R22;
    cf.X -= obj.size.x / 2;
    cf.Y += obj.size.y / 4;
    cf.Z -= obj.size.z;
    DrawMesh(renderer.mcp->cylinderMesh, renderer.blankMaterial, cf_size_to_matrix(cf, obj.size));
}

static void renderMesh(RenderObject3D obj)
{
    
}

static void renderObject(RenderObject3D obj)
{
    setColor(obj.color, obj.transparency);
    switch (obj.shape)
    {
        case RS_Ball:
        {
            renderBall(obj);
        } break;
        case RS_Block:
        {
            renderBlock(obj);
        } break;
        case RS_Cylinder:
        {
            renderCylinder(obj);
        } break;
        case RS_Mesh:
        {
            renderMesh(obj);
        } break;
    }
}

static bool render_object_visible(
    RenderObject3D obj,
    Matrix viewMatrix,
    float tanHalfFovX,
    float tanHalfFovY)
{
    Vector3 position = Vector3Transform(
        (Vector3){obj.cframe.X, obj.cframe.Y, obj.cframe.Z}, viewMatrix);
    float radius = 0.5f * sqrtf(
        obj.size.x * obj.size.x +
        obj.size.y * obj.size.y +
        obj.size.z * obj.size.z);
    float distance = -position.z;

    if (!isfinite(position.x) || !isfinite(position.y) ||
        !isfinite(distance) || !isfinite(radius)) return true;
    if (distance + radius < 0.01f) return false;

    float horizontalRadius = radius * sqrtf(1.0f + tanHalfFovX * tanHalfFovX);
    float verticalRadius = radius * sqrtf(1.0f + tanHalfFovY * tanHalfFovY);
    if (fabsf(position.x) - distance * tanHalfFovX > horizontalRadius) return false;
    if (fabsf(position.y) - distance * tanHalfFovY > verticalRadius) return false;
    return true;
}

void RenderGame3D(Lighting *lighting, Camera3D camera)
{
    if (!lighting)
    {
        renderer.lightScale = 1.0f;
    }
    else
    {
        Color3 ambient = lighting->Ambient;
        Vector3 sunDirection = Lighting_GetSunDirection(lighting);
        float ambientLevel = (ambient.R + ambient.G + ambient.B) / 3.0f;
        float daylight = sunDirection.y > 0.0f ? sunDirection.y : 0.0f;
        renderer.lightScale = clamp_float(
            lighting->Brightness * (ambientLevel + daylight * 0.3f),
            0.0f,
            1.5f);
    }

    int screenWidth = GetScreenWidth();
    int screenHeight = GetScreenHeight();
    float tanHalfFovY = tanf(camera.fovy * DEG2RAD * 0.5f);
    if (camera.projection == CAMERA_PERSPECTIVE &&
        screenWidth > 0 && screenHeight > 0 &&
        isfinite(tanHalfFovY) && tanHalfFovY > 0.0f)
    {
        Matrix viewMatrix = GetCameraMatrix(camera);
        float tanHalfFovX = tanHalfFovY * (float)screenWidth / screenHeight;
        for (int i = 0; i < renderer.objCount; i++)
        {
            if (render_object_visible(
                    renderer.objs[i], viewMatrix, tanHalfFovX, tanHalfFovY))
            {
                renderObject(renderer.objs[i]);
            }
        }
    }
    else
    {
        for (int i = 0; i < renderer.objCount; i++)
        {
            renderObject(renderer.objs[i]);
        }
    }

    renderer.objCount = 0;
}

void Add3DRenderObject(RenderObject3D obj)
{
    if (renderer.objCount == renderer.objCapacity)
    {
        int newCapacity = renderer.objCapacity ? renderer.objCapacity * 2 : 256;
        RenderObject3D *newObjects = realloc(renderer.objs,
            (size_t)newCapacity * sizeof(RenderObject3D));
        if (!newObjects)
        {
            TraceLog(LOG_ERROR, "Renderer: failed to grow render object buffer");
            return;
        }

        renderer.objs = newObjects;
        renderer.objCapacity = newCapacity;
    }

    renderer.objs[renderer.objCount] = obj;
    renderer.objCount++;
}

