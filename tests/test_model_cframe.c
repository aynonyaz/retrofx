#include <assert.h>
#include <math.h>
#include <stdbool.h>
#include <string.h>

#include "model.h"
#include "debug.h"

static bool near(float actual, float expected)
{
    return fabsf(actual - expected) < 0.0001f;
}

static CFrame identity_cframe(void)
{
    return (CFrame){
        .R00 = 1.0f,
        .R11 = 1.0f,
        .R22 = 1.0f
    };
}

Instance **Instance_GetChildren(Instance *instance, int *childCount)
{
    *childCount = instance->childCount;
    return instance->children;
}

bool Instance_IsA(Instance *instance, const char *className)
{
    if (!strcmp(instance->ClassName, className)) return true;
    return !strcmp(instance->ClassName, "Part") && !strcmp(className, "BasePart");
}

void BasePart_SetCFrame(BasePart *part, CFrame cframe)
{
    part->CFrame = cframe;
    part->Position = (Vector3){cframe.X, cframe.Y, cframe.Z};
}

PVInstance *PVInstance_new(const char *className, Instance *parent)
{
    (void)className;
    (void)parent;
    return NULL;
}

void Instance_SetParent(Instance *instance, Instance *parent)
{
    (void)instance;
    (void)parent;
}

Instance **Instance_GetDescendants(Instance *instance, int *descendantCount)
{
    (void)instance;
    *descendantCount = 0;
    return NULL;
}

void serialize_PVInstance(PVInstance *instance, SerializeInstance *serializeInstance)
{
    (void)instance;
    (void)serializeInstance;
}

BoundingBox GetMeshBoundingBox(Mesh mesh)
{
    (void)mesh;
    return (BoundingBox){ 0 };
}

void dbg_printf(const char *type, const char *channel, const char *func, const char *restrict format, ...)
{
    (void)type;
    (void)channel;
    (void)func;
    (void)format;
}

static void test_set_model_cframe_rotates_parts(void)
{
    Model_Instance model = { 0 };
    model.pvinstance.instance.ClassName = "Model";
    model.WorldPivot = identity_cframe();

    BasePart part = { 0 };
    part.pvinstance.instance.ClassName = "Part";
    part.CFrame = identity_cframe();
    part.CFrame.X = 2.0f;
    Instance *children[] = { (Instance*)&part };
    model.pvinstance.instance.children = children;
    model.pvinstance.instance.childCount = 1;

    CFrame target = {
        .X = 10.0f,
        .R02 = 1.0f,
        .R11 = 1.0f,
        .R20 = -1.0f
    };
    Model_SetModelCFrame(&model, target);

    assert(near(part.CFrame.X, 10.0f));
    assert(near(part.CFrame.Y, 0.0f));
    assert(near(part.CFrame.Z, -2.0f));
    assert(near(part.CFrame.R02, 1.0f));
    assert(near(model.WorldPivot.X, 10.0f));
}

static void test_move_to_and_translate_by(void)
{
    Model_Instance model = { 0 };
    model.pvinstance.instance.ClassName = "Model";
    model.WorldPivot = identity_cframe();

    BasePart part = { 0 };
    part.pvinstance.instance.ClassName = "Part";
    part.CFrame = identity_cframe();
    part.CFrame.X = 2.0f;
    Instance *children[] = { (Instance*)&part };
    model.pvinstance.instance.children = children;
    model.pvinstance.instance.childCount = 1;

    Model_MoveTo(&model, (Vector3){10.0f, 0.0f, 0.0f});
    assert(near(model.WorldPivot.X, 10.0f));
    assert(near(part.CFrame.X, 12.0f));

    Model_TranslateBy(&model, (Vector3){-3.0f, 2.0f, 1.0f});
    assert(near(model.WorldPivot.X, 7.0f));
    assert(near(model.WorldPivot.Y, 2.0f));
    assert(near(model.WorldPivot.Z, 1.0f));
    assert(near(part.CFrame.X, 9.0f));
    assert(near(part.CFrame.Y, 2.0f));
    assert(near(part.CFrame.Z, 1.0f));
}

static void test_primary_part_and_nested_pivots(void)
{
    Model_Instance model = { 0 };
    model.pvinstance.instance.ClassName = "Model";
    model.WorldPivot = identity_cframe();

    Model_Instance nested = { 0 };
    nested.pvinstance.instance.ClassName = "Model";
    nested.WorldPivot = identity_cframe();
    nested.WorldPivot.X = 1.0f;

    BasePart primary = { 0 };
    primary.pvinstance.instance.ClassName = "Part";
    primary.CFrame = identity_cframe();
    primary.pvinstance.instance.children = NULL;

    BasePart nestedPart = { 0 };
    nestedPart.pvinstance.instance.ClassName = "Part";
    nestedPart.CFrame = identity_cframe();
    nestedPart.CFrame.X = 1.0f;

    Instance *nestedChildren[] = { (Instance*)&nestedPart };
    nested.pvinstance.instance.children = nestedChildren;
    nested.pvinstance.instance.childCount = 1;

    Instance *children[] = { (Instance*)&primary, (Instance*)&nested };
    model.pvinstance.instance.children = children;
    model.pvinstance.instance.childCount = 2;
    model.PrimaryPart = &primary;

    CFrame target = identity_cframe();
    target.X = 5.0f;
    Model_SetModelCFrame(&model, target);

    assert(near(primary.CFrame.X, 5.0f));
    assert(near(nested.WorldPivot.X, 6.0f));
    assert(near(nestedPart.CFrame.X, 6.0f));
}

int main(void)
{
    test_set_model_cframe_rotates_parts();
    test_move_to_and_translate_by();
    test_primary_part_and_nested_pivots();
    return 0;
}
