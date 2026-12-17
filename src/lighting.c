#include "lighting.h"
#include "sky.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <rlgl.h>

static float clamp_float(float value, float min, float max)
{
    if (!isfinite(value)) return min;
    if (value < min) return min;
    if (value > max) return max;
    return value;
}

static double parse_time_of_day(const char *timeOfDay)
{
    int hours, minutes, seconds;
    char trailing;

    if (!timeOfDay || sscanf(timeOfDay, "%d:%d:%d%c", &hours, &minutes, &seconds, &trailing) != 3 ||
        hours < 0 || hours > 23 || minutes < 0 || minutes > 59 || seconds < 0 || seconds > 59)
    {
        return 12.0 * 60.0;
    }

    return hours * 60.0 + minutes + seconds / 60.0;
}

static Color color_from_color3(Color3 color)
{
    return (Color){
        (unsigned char)(clamp_float(color.R, 0.0f, 1.0f) * 255.0f),
        (unsigned char)(clamp_float(color.G, 0.0f, 1.0f) * 255.0f),
        (unsigned char)(clamp_float(color.B, 0.0f, 1.0f) * 255.0f),
        255
    };
}

static Color color_lerp(Color from, Color to, float amount)
{
    amount = clamp_float(amount, 0.0f, 1.0f);
    return (Color){
        (unsigned char)(from.r + (to.r - from.r) * amount),
        (unsigned char)(from.g + (to.g - from.g) * amount),
        (unsigned char)(from.b + (to.b - from.b) * amount),
        255
    };
}

static Color color_add_shift(Color color, Color3 shift, float strength)
{
    return (Color){
        (unsigned char)clamp_float(color.r + shift.R * 255.0f * strength, 0.0f, 255.0f),
        (unsigned char)clamp_float(color.g + shift.G * 255.0f * strength, 0.0f, 255.0f),
        (unsigned char)clamp_float(color.b + shift.B * 255.0f * strength, 0.0f, 255.0f),
        255
    };
}

static Color color_scale(Color color, float scale)
{
    return (Color){
        (unsigned char)clamp_float(color.r * scale, 0.0f, 255.0f),
        (unsigned char)clamp_float(color.g * scale, 0.0f, 255.0f),
        (unsigned char)clamp_float(color.b * scale, 0.0f, 255.0f),
        255
    };
}

static void draw_sky_vertex(Vector3 position, Color color)
{
    rlColor4ub(color.r, color.g, color.b, color.a);
    rlVertex3f(position.x, position.y, position.z);
}

static Color sky_color_at_height(float height, Color zenith, Color horizon, Color ground)
{
    if (height >= 0.0f)
    {
        return color_lerp(horizon, zenith, powf(height, 0.65f));
    }

    return color_lerp(horizon, ground, clamp_float(-height * 3.0f, 0.0f, 1.0f));
}

static void draw_sky_dome(Vector3 center, Color zenith, Color horizon, Color ground)
{
    const float radius = 850.0f;
    const int rings = 20;
    const int segments = 48;

    rlDisableDepthTest();
    rlDisableDepthMask();
    rlDisableBackfaceCulling();
    rlBegin(RL_TRIANGLES);

    for (int ring = 0; ring < rings; ring++)
    {
        float latitude0 = -PI / 2.0f + PI * ring / rings;
        float latitude1 = -PI / 2.0f + PI * (ring + 1) / rings;

        for (int segment = 0; segment < segments; segment++)
        {
            float longitude0 = 2.0f * PI * segment / segments;
            float longitude1 = 2.0f * PI * (segment + 1) / segments;
            Vector3 directions[4] = {
                { cosf(latitude0) * cosf(longitude0), sinf(latitude0), cosf(latitude0) * sinf(longitude0) },
                { cosf(latitude0) * cosf(longitude1), sinf(latitude0), cosf(latitude0) * sinf(longitude1) },
                { cosf(latitude1) * cosf(longitude1), sinf(latitude1), cosf(latitude1) * sinf(longitude1) },
                { cosf(latitude1) * cosf(longitude0), sinf(latitude1), cosf(latitude1) * sinf(longitude0) }
            };
            Color colors[4];

            for (int i = 0; i < 4; i++)
            {
                colors[i] = sky_color_at_height(directions[i].y, zenith, horizon, ground);
                directions[i].x = center.x + directions[i].x * radius;
                directions[i].y = center.y + directions[i].y * radius;
                directions[i].z = center.z + directions[i].z * radius;
            }

            draw_sky_vertex(directions[0], colors[0]);
            draw_sky_vertex(directions[1], colors[1]);
            draw_sky_vertex(directions[2], colors[2]);
            draw_sky_vertex(directions[0], colors[0]);
            draw_sky_vertex(directions[2], colors[2]);
            draw_sky_vertex(directions[3], colors[3]);
        }
    }

    rlEnd();
    rlEnableBackfaceCulling();
    rlEnableDepthTest();
    rlEnableDepthMask();
}

Lighting *Lighting_new(const char *className, Instance *parent)
{
    Lighting *newInst = (Lighting*)Instance_new(className, parent);

    newInst->instance.DataCost = sizeof(Lighting);
    newInst = realloc(newInst, sizeof(Lighting));

    newInst->Ambient = (Color3){0.4f, 0.4f, 0.4f};
    newInst->Brightness = 2.0f;
    newInst->ColorShift_Bottom = (Color3){0.0f, 0.0f, 0.0f};
    newInst->ColorShift_Top = (Color3){0.0f, 0.0f, 0.0f};
    newInst->GeographicLatitude = 41.733f;
    newInst->TimeOfDay = malloc(9);
    if (newInst->TimeOfDay) memcpy(newInst->TimeOfDay, "14:00:00", 9);
    newInst->LightingChanged = RBXScriptSignal_new();
    newInst->instance.Name = "Lighting";

    if (parent) Instance_SetParent(newInst, parent);

    return newInst;
}

double Lighting_GetMinutesAfterMidnight(Lighting *this)
{
    return parse_time_of_day(this ? this->TimeOfDay : NULL);
}

Vector3 Lighting_GetMoonDirection(Lighting *this)
{
    Vector3 sunDirection = Lighting_GetSunDirection(this);
    return (Vector3){-sunDirection.x, -sunDirection.y, -sunDirection.z};
}

float Lighting_GetMoonPhase(Lighting *this)
{
    return 0.5f;
}

Vector3 Lighting_GetSunDirection(Lighting *this)
{
    const double radiansPerMinute = 2.0 * PI / (24.0 * 60.0);
    double hourAngle = (Lighting_GetMinutesAfterMidnight(this) - 720.0) * radiansPerMinute;
    float latitude = this ? clamp_float(this->GeographicLatitude, -90.0f, 90.0f) * DEG2RAD : 0.0f;
    float cosLatitude = cosf(latitude);
    float cosHour = (float)cos(hourAngle);

    return (Vector3){
        (float)-sin(hourAngle),
        cosLatitude * cosHour,
        -sinf(latitude) * cosHour
    };
}

void Lighting_SetMinutesAfterMidnight(Lighting *this, double minutes)
{
    if (!this || !isfinite(minutes)) return;

    double normalizedMinutes = fmod(minutes, 24.0 * 60.0);
    if (normalizedMinutes < 0.0) normalizedMinutes += 24.0 * 60.0;
    int totalSeconds = (int)floor(normalizedMinutes * 60.0 + 0.5);
    if (totalSeconds >= 24 * 60 * 60) totalSeconds = 0;

    char *timeOfDay = realloc(this->TimeOfDay, 9);
    if (!timeOfDay) return;

    snprintf(timeOfDay, 9, "%02d:%02d:%02d",
        totalSeconds / 3600,
        (totalSeconds / 60) % 60,
        totalSeconds % 60);
    this->TimeOfDay = timeOfDay;
    RBXScriptSignal_Fire(this->LightingChanged, NULL);
}

void Lighting_draw(Lighting *this, Camera camera)
{
    Color3 ambient = this ? this->Ambient : (Color3){0.4f, 0.4f, 0.4f};
    Color3 colorShiftTop = this ? this->ColorShift_Top : (Color3){0.0f, 0.0f, 0.0f};
    Color3 colorShiftBottom = this ? this->ColorShift_Bottom : (Color3){0.0f, 0.0f, 0.0f};
    float brightness = this ? clamp_float(this->Brightness, 0.0f, 4.0f) : 2.0f;
    Vector3 sunDirection = Lighting_GetSunDirection(this);
    float daylight = clamp_float((sunDirection.y + 0.12f) / 0.42f, 0.0f, 1.0f);
    float twilight = clamp_float(1.0f - fabsf(sunDirection.y) * 6.0f, 0.0f, 1.0f);

    Color zenith = color_lerp((Color){8, 13, 35, 255}, (Color){72, 145, 224, 255}, daylight);
    Color horizon = color_lerp((Color){23, 29, 55, 255}, (Color){177, 211, 243, 255}, daylight);
    Color ground = color_lerp((Color){5, 8, 18, 255}, (Color){91, 124, 158, 255}, daylight);
    Color sunset = (Color){255, 139, 77, 255};
    horizon = color_lerp(horizon, sunset, twilight * 0.6f);
    ground = color_lerp(ground, (Color){81, 57, 57, 255}, twilight * 0.3f);

    float brightnessScale = clamp_float(0.65f + brightness * 0.175f, 0.5f, 1.3f);
    zenith = color_add_shift(color_scale(zenith, brightnessScale), colorShiftTop, 0.35f);
    horizon = color_add_shift(color_scale(horizon, brightnessScale), colorShiftBottom, 0.35f);
    ground = color_scale(ground, brightnessScale);

    Color ambientColor = color_from_color3(ambient);
    zenith = color_lerp(zenith, ambientColor, 0.08f);
    horizon = color_lerp(horizon, ambientColor, 0.12f);
    ground = color_lerp(ground, ambientColor, 0.08f);

    Vector3 cameraPosition = camera.position;
    draw_sky_dome(cameraPosition, zenith, horizon, ground);

    Sky *sky = this ? (Sky*)Instance_FindFirstChildOfClass(&this->instance, "Sky") : NULL;
    Sky_draw(sky, camera, cameraPosition, sunDirection, daylight);
}

void serialize_Lighting(Lighting *lighting, SerializeInstance *inst)
{
    serialize_Instance(lighting, inst);

    serialize_atomic(Color3, lighting, Ambient);
    serialize_atomic(float, lighting, Brightness);
    serialize_atomic(Color3, lighting, ColorShift_Bottom);
    serialize_atomic(Color3, lighting, ColorShift_Top);
    serialize_atomic(float, lighting, GeographicLatitude);
    serialize_atomic(string, lighting, TimeOfDay);
}
