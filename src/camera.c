#include "camera.h"
#include "debug.h"
#include <stdlib.h>
#include "datamodel.h"
#include "players.h"
#include "humanoid.h"
#include "model.h"
#include <string.h>
#include <math.h>

DEFAULT_DEBUG_CHANNEL(camera)

#include <rlgl.h>

#define UpdateCamera _UpdateCamera
#define RCAMERA_IMPLEMENTATION
#include "raylib/rcamera.h"
#undef UpdateCamera

Camera_Instance *Camera_new(const char *className, Instance *parent)
{
    Camera_Instance *newInst = Instance_new("Camera", parent);

    newInst->instance.DataCost = sizeof(Camera_Instance);
    newInst = realloc(newInst, sizeof(Camera_Instance));

    newInst->CameraType = CameraType_Custom;
    newInst->camera = (Camera){ 0 };
    newInst->camera.position = (Vector3){ 0.0f, 2.0f, 4.0f };    // Camera position
    newInst->camera.target = (Vector3){ 0.0f, 2.0f, 0.0f };      // Camera looking at point
    newInst->camera.up = (Vector3){ 0.0f, 1.0f, 0.0f };          // Camera up vector (rotation towards target)
    newInst->camera.fovy = 60.0f;                                // Camera field-of-view Y
    newInst->camera.projection = CAMERA_PERSPECTIVE;             // Camera projection type
    newInst->orbitYaw = 0.0f;
    newInst->orbitPitch = 0.25f;
    newInst->orbitDistance = 10.0f;
    newInst->orbitInitialized = false;

    if (parent) Instance_SetParent(newInst, parent);

    return newInst;
}

void Camera_PanUnits(Camera_Instance *this, int units)
{
    this->orbitYaw += units * DEG2RAD;
    this->orbitInitialized = true;
}

void Camera_TiltUnits(Camera_Instance *this, int units)
{
    this->orbitPitch = Clamp(this->orbitPitch + units * DEG2RAD, -0.5f, 1.0f);
    this->orbitInitialized = true;
}

bool Camera_Zoom(Camera_Instance *this, float distance)
{
    float oldDistance = this->orbitDistance;
    this->orbitDistance = Clamp(this->orbitDistance + distance, 4.0f, 40.0f);
    this->orbitInitialized = true;
    return this->orbitDistance != oldDistance;
}

static BasePart *camera_subject_part(Camera_Instance *this, Player *player)
{
    if (this->CameraSubject)
    {
        if (Instance_IsA(this->CameraSubject, "BasePart")) return (BasePart*)this->CameraSubject;
        if (!strcmp(this->CameraSubject->ClassName, "Humanoid"))
        {
            return Humanoid_GetRootPart((Humanoid*)this->CameraSubject);
        }
        if (Instance_IsA(this->CameraSubject, "Model"))
        {
            Model_Instance *model = (Model_Instance*)this->CameraSubject;
            return model->PrimaryPart;
        }
    }

    return player && player->Character ? player->Character->PrimaryPart : NULL;
}

void Camera_Process(Camera_Instance *this)
{
    Players *players = ServiceProvider_GetService(GetDataModel(), "Players");
    Player *player = players ? players->LocalPlayer : NULL;
    BasePart *subject = camera_subject_part(this, player);

    if (subject && this->CameraType != CameraType_Scriptable)
    {
        if (!this->orbitInitialized)
        {
            this->orbitYaw = 0.0f;
            this->orbitPitch = 0.25f;
            this->orbitDistance = 10.0f;
            this->orbitInitialized = true;
        }

        Vector2 mouseDelta = GetMouseDelta();
        this->orbitYaw -= mouseDelta.x * 0.003f;
        this->orbitPitch = Clamp(this->orbitPitch - mouseDelta.y * 0.003f, -0.5f, 1.0f);
        Camera_Zoom(this, -GetMouseWheelMove());

        this->camera.target = Vector3Add(subject->Position, (Vector3){0.0f, 1.0f, 0.0f});
        float horizontalDistance = cosf(this->orbitPitch) * this->orbitDistance;
        this->camera.position = Vector3Add(this->camera.target, (Vector3){
            sinf(this->orbitYaw) * horizontalDistance,
            sinf(this->orbitPitch) * this->orbitDistance,
            cosf(this->orbitYaw) * horizontalDistance
        });
        this->camera.up = (Vector3){0.0f, 1.0f, 0.0f};
    }
    else if (this->CameraType != CameraType_Scriptable)
    {
        _UpdateCamera(&this->camera, CAMERA_FREE);
    }
}

void serialize_Camera(Camera_Instance *camera, SerializeInstance *inst)
{
    DataModel *datamodel = GetDataModel();
    camera = datamodel->Workspace->CurrentCamera;

    serialize_Instance(camera, inst);

    //camera->instance.ClassName = "Camera";

    serialize_atomic(Ref, camera, CameraSubject);
    serialize_atomic(token, camera, CameraType);
    serialize_atomic(CoordinateFrame, camera, CoordinateFrame);
    serialize_atomic(CoordinateFrame, camera, Focus);
}
