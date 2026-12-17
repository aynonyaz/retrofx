#include "physics.h"

#include "basepart.h"
#include "humanoid.h"
#include "model.h"
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

typedef struct PhysicsBox {
    Vector3 center;
    Vector3 halfSize;
} PhysicsBox;

typedef struct PhysicsHumanoid {
    Humanoid *humanoid;
    BasePart *root;
    Vector3 initialPosition;
} PhysicsHumanoid;

static float component(Vector3 value, int axis)
{
    if (axis == 0) return value.x;
    if (axis == 1) return value.y;
    return value.z;
}

static void set_component(Vector3 *value, int axis, float componentValue)
{
    if (axis == 0) value->x = componentValue;
    else if (axis == 1) value->y = componentValue;
    else value->z = componentValue;
}

static PhysicsBox part_box(BasePart *part)
{
    Vector3 halfSize = {
        fabsf(part->size.x)*0.5f,
        fabsf(part->size.y)*0.5f,
        fabsf(part->size.z)*0.5f
    };
    CFrame cf = part->CFrame;

    return (PhysicsBox){
        .center = part->Position,
        .halfSize = {
            fabsf(cf.R00)*halfSize.x + fabsf(cf.R01)*halfSize.y + fabsf(cf.R02)*halfSize.z,
            fabsf(cf.R10)*halfSize.x + fabsf(cf.R11)*halfSize.y + fabsf(cf.R12)*halfSize.z,
            fabsf(cf.R20)*halfSize.x + fabsf(cf.R21)*halfSize.y + fabsf(cf.R22)*halfSize.z
        }
    };
}

static Humanoid *part_humanoid(BasePart *part)
{
    Instance *ancestor = part->pvinstance.instance.Parent;
    while (ancestor)
    {
        if (!strcmp(ancestor->ClassName, "Model"))
        {
            int childCount = 0;
            Instance **children = Instance_GetChildren(ancestor, &childCount);
            for (int i = 0; i < childCount; i++)
            {
                if (children[i] && !strcmp(children[i]->ClassName, "Humanoid"))
                {
                    return (Humanoid*)children[i];
                }
            }
        }
        ancestor = ancestor->Parent;
    }

    return NULL;
}

static bool same_humanoid(BasePart *a, BasePart *b)
{
    Humanoid *owner = part_humanoid(a);
    return owner && owner == part_humanoid(b);
}

static bool overlaps_on_other_axes(PhysicsBox a, PhysicsBox b, int axis)
{
    for (int i = 0; i < 3; i++)
    {
        if (i == axis) continue;
        if (fabsf(component(a.center, i) - component(b.center, i)) >=
            component(a.halfSize, i) + component(b.halfSize, i) - 0.0001f)
        {
            return false;
        }
    }
    return true;
}

static bool move_axis(
    BasePart *part,
    Instance **instances,
    int instanceCount,
    int axis,
    float delta,
    Humanoid *owner)
{
    if (delta == 0.0f) return false;

    PhysicsBox body = part_box(part);
    float oldCenter = component(body.center, axis);
    float resolvedCenter = oldCenter + delta;
    float halfSize = component(body.halfSize, axis);

    if (part->CanCollide)
    {
        for (int i = 0; i < instanceCount; i++)
        {
            Instance *instance = instances[i];
            if (!instance || !Instance_IsA(instance, "BasePart")) continue;

            BasePart *other = (BasePart*)instance;
            if (other == part || !other->CanCollide || same_humanoid(part, other)) continue;

            PhysicsBox obstacle = part_box(other);
            if (!overlaps_on_other_axes(body, obstacle, axis)) continue;

            float obstacleCenter = component(obstacle.center, axis);
            float obstacleHalfSize = component(obstacle.halfSize, axis);
            float obstacleMin = obstacleCenter - obstacleHalfSize;
            float obstacleMax = obstacleCenter + obstacleHalfSize;
            float bodyMin = oldCenter - halfSize;
            float bodyMax = oldCenter + halfSize;

            if (delta > 0.0f &&
                bodyMax <= obstacleMin + 0.0001f &&
                resolvedCenter + halfSize > obstacleMin)
            {
                float contact = obstacleMin - halfSize;
                if (contact < resolvedCenter) resolvedCenter = contact;
            }
            else if (delta < 0.0f &&
                bodyMin >= obstacleMax - 0.0001f &&
                resolvedCenter - halfSize < obstacleMax)
            {
                float contact = obstacleMax + halfSize;
                if (contact > resolvedCenter) resolvedCenter = contact;
            }
        }
    }

    bool collided = fabsf(resolvedCenter - (oldCenter + delta)) > 0.0001f;
    if (collided)
    {
        set_component(&part->Velocity, axis, 0.0f);
        if (axis == 1 && delta < 0.0f && owner) owner->Grounded = true;
    }

    set_component(&part->Position, axis, resolvedCenter);
    BasePart_SetPosition(part, part->Position);
    return collided;
}

static void step_part(
    BasePart *part,
    Instance **instances,
    int instanceCount,
    float gravity,
    float deltaTime)
{
    Humanoid *owner = part_humanoid(part);
    if (part->Anchored)
    {
        part->Velocity = (Vector3){0};
        if (owner && Humanoid_GetRootPart(owner) == part) owner->Grounded = true;
        return;
    }

    part->Velocity.y -= gravity*deltaTime;
    move_axis(part, instances, instanceCount, 0, part->Velocity.x*deltaTime, owner);
    move_axis(part, instances, instanceCount, 2, part->Velocity.z*deltaTime, owner);
    move_axis(part, instances, instanceCount, 1, part->Velocity.y*deltaTime, owner);
}

void Physics_Step(Workspace *workspace, float deltaTime)
{
    if (!workspace || !isfinite(deltaTime) || deltaTime <= 0.0f) return;

    int instanceCount = 0;
    Instance **instances = Instance_GetDescendants((Instance*)workspace, &instanceCount);
    if (!instances || instanceCount <= 0)
    {
        free(instances);
        return;
    }

    int humanoidCount = 0;
    for (int i = 0; i < instanceCount; i++)
    {
        if (instances[i] && !strcmp(instances[i]->ClassName, "Humanoid")) humanoidCount++;
    }

    PhysicsHumanoid *humanoids = humanoidCount > 0 ?
        calloc((size_t)humanoidCount, sizeof(PhysicsHumanoid)) : NULL;
    if (humanoidCount > 0 && !humanoids)
    {
        fprintf(stderr, "Physics_Step: failed to allocate humanoid state\n");
        free(instances);
        return;
    }

    int humanoidIndex = 0;
    for (int i = 0; i < instanceCount; i++)
    {
        if (!instances[i] || strcmp(instances[i]->ClassName, "Humanoid")) continue;

        Humanoid *humanoid = (Humanoid*)instances[i];
        BasePart *root = Humanoid_GetRootPart(humanoid);
        humanoid->Grounded = false;
        if (root)
        {
            humanoids[humanoidIndex++] = (PhysicsHumanoid){
                .humanoid = humanoid,
                .root = root,
                .initialPosition = root->Position
            };
        }
    }

    float remaining = fminf(deltaTime, 0.1f);
    const float maxStep = 1.0f/60.0f;
    while (remaining > 0.0f)
    {
        float step = fminf(remaining, maxStep);
        for (int i = 0; i < instanceCount; i++)
        {
            if (!instances[i] || !Instance_IsA(instances[i], "BasePart")) continue;

            BasePart *part = (BasePart*)instances[i];
            Humanoid *owner = part_humanoid(part);
            if (owner && Humanoid_GetRootPart(owner) != part) continue;
            step_part(part, instances, instanceCount, workspace->Gravity, step);
        }
        remaining -= step;
    }

    for (int i = 0; i < humanoidIndex; i++)
    {
        Vector3 delta = Vector3Subtract(humanoids[i].root->Position, humanoids[i].initialPosition);
        Humanoid_TranslateAssembly(humanoids[i].humanoid, delta);
    }

    free(humanoids);
    free(instances);
}
