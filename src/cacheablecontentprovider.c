#include "cacheablecontentprovider.h"
#include <stdlib.h>
#include "httpservice.h"
#include <raylib.h>
#include <string.h>
#include "datamodel.h"
#include "debug.h"

DEFAULT_DEBUG_CHANNEL(cacheablecontentprovider);

CacheableContentProvider *CacheableContentProvider_new(const char *className, Instance *parent)
{
    CacheableContentProvider *newInst = Instance_new(className, parent);

    newInst->instance.DataCost = sizeof(CacheableContentProvider);
    newInst = realloc(newInst, sizeof(CacheableContentProvider));

    return newInst;
}

long CacheableContentProvider_GetAssetIdFromContent(CacheableContentProvider *this, const char *content)
{
    long assetid = 0;
    int parsed = 0;

    if (!content || *content == 0) return 0;

    //printf("Get Asset Id from %s\n", content);
    if (!strncmp(content, "http://www.roblox.com/asset", 27))
    {
        parsed = sscanf(content, "http://www.roblox.com/asset/?id=%ld", &assetid);
    }
    else if (!strncmp(content, "rbxassetid://", 13))
    {
        parsed = sscanf(content, "rbxassetid://%ld", &assetid);
    }
    else if (!strncmp(content, "https://assetdelivery.roblox.com/v1/", 36))
    {
        parsed = sscanf(content, "https://assetdelivery.roblox.com/v1/asset/?id=%ld", &assetid);
    }
    else
    {
        FIXME("Don't know URL format %s\n", content);
        return 0;
    }

    return parsed == 1 && assetid > 0 ? assetid : 0;
}

const char *CacheableContentProvider_LoadAssetDelivery(CacheableContentProvider *this, long assetId, int *dataSize)
{
    if (!dataSize) return NULL;

    const char *url = TextFormat("https://assetdelivery.roblox.com/v2/assetId/%ld", assetId);
    printf("Our thing is: %s\n", url);

    HttpService *httpService = ServiceProvider_GetService(GetDataModel(), "HttpService");
    int responseSize = 0;
    const char *jsonundecoded = HttpService_GetAsync(httpService, url, &responseSize);
    if (!jsonundecoded || responseSize <= 0)
    {
        free((void*)jsonundecoded);
        *dataSize = 0;
        return NULL;
    }

    cJSON *json = HttpService_JSONDecode(httpService, jsonundecoded);

    printf("%s\n", jsonundecoded);
    if (!json)
    {
        free((void*)jsonundecoded);
        *dataSize = 0;
        return NULL;
    }

    cJSON *locations = cJSON_GetObjectItem(json, "locations");
    cJSON *location = cJSON_GetArrayItem(locations, 0);
    const char *newUrl = cJSON_GetStringValue(cJSON_GetObjectItem(location, "location"));
    if (!newUrl)
    {
        *dataSize = 0;
        cJSON_Delete(json);
        free((void*)jsonundecoded);
        return NULL;
    }
    printf("Redirecting to %s.\n", newUrl);

    const char *assetData = HttpService_GetAsync(httpService, newUrl, dataSize);
    cJSON_Delete(json);
    free((void*)jsonundecoded);
    return assetData;
}
