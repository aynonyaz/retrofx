#include <assert.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "physics.h"
#include "humanoid.h"

bool Instance_IsA(Instance *instance, const char *className)
{
    if (!strcmp(instance->ClassName, className)) return true;
    return !strcmp(instance->ClassName, "Part") && !strcmp(className, "BasePart");
}

Instance **Instance_GetChildren(Instance *instance, int *childCount)
{
    *childCount = instance->childCount;
    return instance->children;
}

BasePart *Humanoid_GetRootPart(Humanoid *humanoid)
{
    (void)humanoid;
    return NULL;
}

void Humanoid_TranslateAssembly(Humanoid *humanoid, Vector3 delta)
{
    (void)humanoid;
    (void)delta;
}

void BasePart_SetPosition(BasePart *part, Vector3 position)
{
    part->Position = position;
    part->CFrame.X = position.x;
    part->CFrame.Y = position.y;
    part->CFrame.Z = position.z;
}

static BasePart make_part(Vector3 position, Vector3 size, bool anchored, bool canCollide)
{
    BasePart part = {0};
    part.pvinstance.instance.ClassName = "Part";
    part.Position = position;
    part.CFrame.R00 = 1.0f;
    part.CFrame.R11 = 1.0f;
    part.CFrame.R22 = 1.0f;
    part.CFrame.X = position.x;
    part.CFrame.Y = position.y;
    part.CFrame.Z = position.z;
    part.size = size;
    part.Anchored = anchored;
    part.CanCollide = canCollide;
    return part;
}

static void test_gravity_and_collisions(void)
{
    Workspace workspace = {0};
    workspace.Gravity = 196.2f;

    BasePart floor = make_part((Vector3){0.0f, 0.0f, 0.0f}, (Vector3){20.0f, 1.0f, 20.0f}, true, true);
    BasePart falling = make_part((Vector3){0.0f, 3.0f, 0.0f}, (Vector3){1.0f, 1.0f, 1.0f}, false, true);
    BasePart ghost = make_part((Vector3){4.0f, 3.0f, 0.0f}, (Vector3){1.0f, 1.0f, 1.0f}, false, false);
    BasePart anchored = make_part((Vector3){8.0f, 5.0f, 0.0f}, (Vector3){1.0f, 1.0f, 1.0f}, true, true);
    anchored.Velocity = (Vector3){2.0f, 3.0f, 4.0f};

    Instance *children[] = {
        (Instance*)&floor,
        (Instance*)&falling,
        (Instance*)&ghost,
        (Instance*)&anchored
    };
    workspace.rootinstance.model.pvinstance.instance.children = children;
    workspace.rootinstance.model.pvinstance.instance.childCount = 4;

    for (int i = 0; i < 120; i++) Physics_Step(&workspace, 1.0f/60.0f);

    assert(fabsf(falling.Position.y - 1.0f) < 0.01f);
    assert(fabsf(falling.Velocity.y) < 0.0001f);
    assert(ghost.Position.y < 0.0f);
    assert(fabsf(anchored.Position.y - 5.0f) < 0.0001f);
    assert(fabsf(anchored.Velocity.x) < 0.0001f);
    assert(fabsf(anchored.Velocity.y) < 0.0001f);
    assert(fabsf(anchored.Velocity.z) < 0.0001f);
}

static void test_large_collision_obstacle(void)
{
    Workspace workspace = {0};
    workspace.Gravity = 196.2f;

    BasePart floor = make_part(
        (Vector3){0.0f, 0.0f, 0.0f}, (Vector3){1200.0f, 1.0f, 1200.0f}, true, true);
    BasePart falling = make_part(
        (Vector3){300.0f, 3.0f, -250.0f}, (Vector3){1.0f, 1.0f, 1.0f}, false, true);
    Instance *children[] = {(Instance*)&floor, (Instance*)&falling};
    workspace.rootinstance.model.pvinstance.instance.children = children;
    workspace.rootinstance.model.pvinstance.instance.childCount = 2;

    for (int i = 0; i < 120; i++) Physics_Step(&workspace, 1.0f/60.0f);

    assert(fabsf(falling.Position.y - 1.0f) < 0.01f);
    assert(fabsf(falling.Velocity.y) < 0.0001f);
}

int main(void)
{
    test_gravity_and_collisions();
    test_large_collision_obstacle();
    return 0;
}
