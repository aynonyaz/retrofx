#include "texturecontentprovider.h"
#include <stdio.h>
#include <stdlib.h>

TextureContentProvider *TextureContentProvider_new(const char *className, Instance *parent)
{
    TextureContentProvider *newInst = CacheableContentProvider_new(className, parent);

    newInst->cacheablecontentprovider.instance.DataCost = sizeof(TextureContentProvider);
    newInst = realloc(newInst, sizeof(TextureContentProvider));

    newInst->studsTexture = LoadTexture("staticdata/studs.dds");
    if (!IsTextureValid(newInst->studsTexture))
    {
        TraceLog(LOG_WARNING, "Could not load staticdata/studs.dds");
    }
    newInst->tilingShader = LoadShader("staticdata/default.vs", "staticdata/repeat.fs");

    newInst->texturesEnabled = true;

    if (parent) Instance_SetParent(newInst, parent);

    return newInst;
}

Texture2D TextureContentProvider_LoadTextureAsset(TextureContentProvider *this, const char *content)
{
    if (!this || !content || !content[0]) return (Texture2D){0};

    long assetid = CacheableContentProvider_GetAssetIdFromContent(this, content);

    if (assetid == 0) return (Texture2D){0};

    if (FileExists(TextFormat("cache/%ld.png", assetid)))
    {
        if (!this->texturesEnabled)
        {
            return (Texture2D){0};
        }

        Texture2D texture = LoadTexture(TextFormat("cache/%ld.png", assetid));
        if (!IsTextureValid(texture))
        {
            TraceLog(LOG_WARNING, "Could not load cached texture asset %ld", assetid);
        }
        return texture;
    }

    if (!this->texturesEnabled) return (Texture2D){0};

    int dataSize = 0;
    const char *data = CacheableContentProvider_LoadAssetDelivery(this, assetid, &dataSize);
    if (!data || dataSize <= 0)
    {
        TraceLog(LOG_WARNING, "Could not download texture asset %ld", assetid);
        free((void*)data);
        return (Texture2D){0};
    }

    Image img = LoadImageFromMemory(".png", data, dataSize);
    free((void*)data);
    if (!IsImageValid(img))
    {
        TraceLog(LOG_WARNING, "Texture asset %ld is not a valid PNG image", assetid);
        return (Texture2D){0};
    }

    if (!DirectoryExists("cache")) MakeDirectory("cache");
    ExportImage(img, TextFormat("cache/%ld.png", assetid));
    Texture2D texture = LoadTextureFromImage(img);
    UnloadImage(img);

    if (!IsTextureValid(texture))
    {
        TraceLog(LOG_WARNING, "Could not create texture asset %ld", assetid);
    }
    return texture;
}
