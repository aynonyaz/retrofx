#include <raylib.h>
#include "model.h"
#include "debug.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "part.h"

DEFAULT_DEBUG_CHANNEL(model)

static CFrame model_cframe_identity(void)
{
    return (CFrame){
        .R00 = 1.0f,
        .R11 = 1.0f,
        .R22 = 1.0f
    };
}

static CFrame model_cframe_multiply(CFrame a, CFrame b)
{
    CFrame result = { 0 };

    result.R00 = a.R00*b.R00 + a.R01*b.R10 + a.R02*b.R20;
    result.R01 = a.R00*b.R01 + a.R01*b.R11 + a.R02*b.R21;
    result.R02 = a.R00*b.R02 + a.R01*b.R12 + a.R02*b.R22;
    result.R10 = a.R10*b.R00 + a.R11*b.R10 + a.R12*b.R20;
    result.R11 = a.R10*b.R01 + a.R11*b.R11 + a.R12*b.R21;
    result.R12 = a.R10*b.R02 + a.R11*b.R12 + a.R12*b.R22;
    result.R20 = a.R20*b.R00 + a.R21*b.R10 + a.R22*b.R20;
    result.R21 = a.R20*b.R01 + a.R21*b.R11 + a.R22*b.R21;
    result.R22 = a.R20*b.R02 + a.R21*b.R12 + a.R22*b.R22;

    result.X = a.X + a.R00*b.X + a.R01*b.Y + a.R02*b.Z;
    result.Y = a.Y + a.R10*b.X + a.R11*b.Y + a.R12*b.Z;
    result.Z = a.Z + a.R20*b.X + a.R21*b.Y + a.R22*b.Z;

    return result;
}

static CFrame model_cframe_inverse(CFrame cframe)
{
    CFrame result = {
        .R00 = cframe.R00,
        .R01 = cframe.R10,
        .R02 = cframe.R20,
        .R10 = cframe.R01,
        .R11 = cframe.R11,
        .R12 = cframe.R21,
        .R20 = cframe.R02,
        .R21 = cframe.R12,
        .R22 = cframe.R22
    };

    result.X = -(result.R00*cframe.X + result.R01*cframe.Y + result.R02*cframe.Z);
    result.Y = -(result.R10*cframe.X + result.R11*cframe.Y + result.R12*cframe.Z);
    result.Z = -(result.R20*cframe.X + result.R21*cframe.Y + result.R22*cframe.Z);
    return result;
}

static void model_transform_descendant(Instance *instance, CFrame transform)
{
    if (!instance) return;

    if (Instance_IsA(instance, "BasePart"))
    {
        BasePart *part = (BasePart*)instance;
        BasePart_SetCFrame(part, model_cframe_multiply(transform, part->CFrame));
    }

    if (Instance_IsA(instance, "Model"))
    {
        Model_Instance *model = (Model_Instance*)instance;
        model->WorldPivot = model_cframe_multiply(transform, model->WorldPivot);
    }

    int childCount = 0;
    Instance **children = Instance_GetChildren(instance, &childCount);
    for (int i = 0; i < childCount; i++)
    {
        model_transform_descendant(children[i], transform);
    }
}

void model_draw(Model_Instance *mdl)
{
    //CFrame cf = Model_GetModelCFrame(mdl);
    //DrawCube((Vector3){cf.X, cf.Y, cf.Z}, 1, 1, 1, WHITE);
}

Model_Instance *Model_new(const char *className, Instance *parent)
{
    Model_Instance *newInst = PVInstance_new(className, parent);

    newInst->pvinstance.instance.DataCost = sizeof(Model_Instance);
    newInst->pvinstance.drawFunc = model_draw;

    newInst = realloc(newInst, sizeof(Model_Instance));
    newInst->PrimaryPart = NULL;

    newInst->WorldPivot = model_cframe_identity();

    if (!strcmp(newInst->pvinstance.instance.ClassName, "Model") && parent) Instance_SetParent(newInst, parent);

    return newInst;
}

void Model_BreakJoints(Model_Instance *this)
{
    FIXME("this %p stub!\n", this);
}

CFrame Model_GetModelCFrame(Model_Instance *this)
{
    if (this->PrimaryPart) return this->PrimaryPart->CFrame;

    return this->WorldPivot;
}

void Model_SetModelCFrame(Model_Instance *this, CFrame cframe)
{
    CFrame current = Model_GetModelCFrame(this);
    CFrame transform = model_cframe_multiply(cframe, model_cframe_inverse(current));

    int childCount = 0;
    Instance **children = Instance_GetChildren((Instance*)this, &childCount);
    for (int i = 0; i < childCount; i++)
    {
        model_transform_descendant(children[i], transform);
    }

    this->WorldPivot = cframe;
}

Vector3 Model_GetModelSize(Model_Instance *this)
{
    return Model_GetBoundingBox(this).size;
}

static BoundingBox GetModelBoundingBoxNoTransform(Model model, Vector3 *positions)
{
    BoundingBox bounds = { 0 };

    if (model.meshCount > 0)
    {
        Vector3 temp = { 0 };
        bounds = GetMeshBoundingBox(model.meshes[0]);

        for (int i = 1; i < model.meshCount; i++)
        {
            BoundingBox tempBounds = GetMeshBoundingBox(model.meshes[i]);
            tempBounds.max = Vector3Add(tempBounds.max, positions[i]);
            tempBounds.min = Vector3Add(tempBounds.min, positions[i]);

            temp.x = (bounds.min.x < tempBounds.min.x)? bounds.min.x : tempBounds.min.x;
            temp.y = (bounds.min.y < tempBounds.min.y)? bounds.min.y : tempBounds.min.y;
            temp.z = (bounds.min.z < tempBounds.min.z)? bounds.min.z : tempBounds.min.z;
            bounds.min = temp;

            temp.x = (bounds.max.x > tempBounds.max.x)? bounds.max.x : tempBounds.max.x;
            temp.y = (bounds.max.y > tempBounds.max.y)? bounds.max.y : tempBounds.max.y;
            temp.z = (bounds.max.z > tempBounds.max.z)? bounds.max.z : tempBounds.max.z;
            bounds.max = temp;
        }
    }

    return bounds;
}

ModelBoundingBox Model_GetBoundingBox(Model_Instance *this)
{
    ModelBoundingBox ret = { 0 };
    Model mdl = { 0 };

    int descendantCount = 0;
    Instance **descendants = Instance_GetDescendants(this, &descendantCount);
    Vector3 *positions = NULL;

    for (int i = 0; i < descendantCount; i++)
    {
        if (Instance_IsA(descendants[i], "Part"))
        {
            mdl.meshCount++;
            mdl.meshes = realloc(mdl.meshes, mdl.meshCount * sizeof(Mesh));
            mdl.meshes[mdl.meshCount - 1] = ((Part*)descendants[i])->mesh;
            positions = realloc(positions, mdl.meshCount * sizeof(Vector3));
            positions[mdl.meshCount - 1] = ((Part*)descendants[i])->formfactorpart.basepart.Position;
        }
    }

    BoundingBox box = GetModelBoundingBoxNoTransform(mdl, positions);

    free(mdl.meshes);
    free(descendants);

    ret.size = Vector3Subtract(box.max, box.min);
    Vector3 position = Vector3Lerp(box.min, box.max, 0.5f);
    //printf("max = %s, min = %s.\n", debugstr_vector3(box.max), debugstr_vector3(box.min));

    ret.orientation.X = position.x;
    ret.orientation.Y = position.y;
    ret.orientation.Z = position.z;

    return ret;
}

void Model_MakeJoints(Model_Instance *this)
{
    FIXME("this %p stub!\n", this);
}

void Model_MoveTo(Model_Instance *this, Vector3 position)
{
    CFrame cframe = Model_GetModelCFrame(this);
    cframe.X = position.x;
    cframe.Y = position.y;
    cframe.Z = position.z;
    Model_SetModelCFrame(this, cframe);
}

void Model_TranslateBy(Model_Instance *this, Vector3 delta)
{
    CFrame cframe = Model_GetModelCFrame(this);
    cframe.X += delta.x;
    cframe.Y += delta.y;
    cframe.Z += delta.z;
    Model_SetModelCFrame(this, cframe);
}

void serialize_Model(Model_Instance *model, SerializeInstance *inst)
{
    serialize_PVInstance(model, inst);

    _serialize_atomic(inst, (Serialization){Serialize_CoordinateFrame, "CoordinateFrame", &inst->modelOffset});
    serialize_atomic(string, model, ModelMeshData);
    serialize_atomic(Ref, model, PrimaryPart);
}
