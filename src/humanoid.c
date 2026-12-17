#include "humanoid.h"
#include "model.h"
#include "basepart.h"
#include "datamodel.h"
#include <string.h>
#include <stdlib.h>
#include <math.h>

Humanoid *Humanoid_new(const char *className, Instance *parent)
{
    Humanoid *newInst = Instance_new(className, parent);
    ((Instance*)newInst)->DataCost = sizeof(*newInst);
    newInst = realloc(newInst, sizeof(*newInst)); 

    newInst->WalkSpeed = 16.0f;
    newInst->JumpPower = 50.0f;
    newInst->Health = 100.0f;
    newInst->MoveDirection = (Vector3){0};
    newInst->Grounded = false;
    newInst->JumpRequested = false;
    newInst->didBakeText = false;
    newInst->bakedText = (Texture2D){0};
    
    if (parent) Instance_SetParent((Instance*)newInst, parent);

    return newInst;
}

void serialize_Humanoid(Humanoid *humanoid, SerializeInstance *inst)
{
    serialize_Instance(humanoid, inst);
    serialize_atomic(float, humanoid, WalkSpeed);
    serialize_atomic(float, humanoid, JumpPower);
    serialize_atomic(float, humanoid, Health);
}

BasePart *Humanoid_GetRootPart(Humanoid *humanoid)
{
    if (!humanoid || !humanoid->instance.Parent) return NULL;

    Model_Instance *model = (Model_Instance*)humanoid->instance.Parent;
    if (model->PrimaryPart) return model->PrimaryPart;

    Instance *root = Instance_FindFirstChild(model, "HumanoidRootPart", false);
    if (!root) root = Instance_FindFirstChild(model, "Torso", false);
    if (!root) root = Instance_FindFirstChild(model, "Head", false);
    if (root && Instance_IsA(root, "BasePart")) return (BasePart*)root;
    return NULL;
}

void Humanoid_SetMoveDirection(Humanoid *humanoid, Vector3 direction)
{
    if (!humanoid) return;

    direction.y = 0.0f;
    float length = sqrtf(direction.x*direction.x + direction.z*direction.z);
    if (length > 1.0f)
    {
        direction.x /= length;
        direction.z /= length;
    }

    humanoid->MoveDirection = direction;
}

void Humanoid_RequestJump(Humanoid *humanoid)
{
    if (humanoid) humanoid->JumpRequested = true;
}

void Humanoid_Update(Humanoid *humanoid)
{
    BasePart *root = Humanoid_GetRootPart(humanoid);
    if (!root) return;

    root->Velocity.x = humanoid->MoveDirection.x * humanoid->WalkSpeed;
    root->Velocity.z = humanoid->MoveDirection.z * humanoid->WalkSpeed;

    if (humanoid->JumpRequested && humanoid->Grounded)
    {
        root->Velocity.y = humanoid->JumpPower;
        humanoid->Grounded = false;
    }

    humanoid->JumpRequested = false;
}

static void translate_assembly_recursive(Instance *instance, BasePart *root, Vector3 delta)
{
    if (!instance) return;
    if (Instance_IsA(instance, "BasePart") && instance != (Instance*)root)
    {
        BasePart *part = (BasePart*)instance;
        BasePart_SetPosition(part, Vector3Add(part->Position, delta));
        part->Velocity = root->Velocity;
    }

    int childCount = 0;
    Instance **children = Instance_GetChildren(instance, &childCount);
    for (int i = 0; i < childCount; i++)
    {
        translate_assembly_recursive(children[i], root, delta);
    }
}

void Humanoid_TranslateAssembly(Humanoid *humanoid, Vector3 delta)
{
    if (!humanoid || !humanoid->instance.Parent) return;

    BasePart *root = Humanoid_GetRootPart(humanoid);
    if (!root) return;
    translate_assembly_recursive(humanoid->instance.Parent, root, delta);
}

void Humanoid_Draw(Humanoid *this)
{
    if (!this->didBakeText && this->instance.Parent)
    {
        Image textImg = GenImageColor(512, 128, MAGENTA);
        ImageDrawText(&textImg, this->instance.Parent->Name, 0, 0, 50, WHITE);
    
        this->bakedText = LoadTextureFromImage(textImg);
        UnloadImage(textImg);
        this->didBakeText = true;
    }

    Vector3 point;

    //if (!strcmp(this->instance.Parent->ClassName, "Model"))
    {
        Model_Instance *mdl = this->instance.Parent;
        BasePart *head = Instance_FindFirstChild(mdl, "Head", false);
        //if (!Instance_IsA(head, "BasePart")) return;
        
        if (head)
        {
            point = head->Position;
        }
        else
        {
            CFrame cf = Model_GetModelCFrame(mdl);
            point = (Vector3){cf.X, cf.Y, cf.Z};
        }

        point.y += 2;

        DrawBillboard(GetDataModel()->Workspace->CurrentCamera->camera, this->bakedText, point, 1.0f, WHITE);
        
    }
    //else
    {
    //    return;
    }
}

