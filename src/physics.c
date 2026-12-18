#include "physics.h"

#include "basepart.h"
#include "humanoid.h"
#include "model.h"
#include <math.h>
#include <limits.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

typedef struct PhysicsBox {
    Vector3 center;
    Vector3 halfSize;
} PhysicsBox;

typedef struct PhysicsHumanoid {
    Humanoid *humanoid;
    Instance *model;
    BasePart *root;
    Vector3 initialPosition;
} PhysicsHumanoid;

typedef struct PhysicsBody {
    BasePart *part;
    Humanoid *owner;
    PhysicsBox box;
    bool simulate;
    unsigned int queryStamp;
} PhysicsBody;

typedef struct PhysicsSpatialEntry {
    int x;
    int y;
    int z;
    int bodyIndex;
    int next;
} PhysicsSpatialEntry;

static Instance **physicsInstances;
static int physicsInstanceCapacity;
static int physicsInstanceCount;
static PhysicsBody *physicsBodies;
static int physicsBodyCapacity;
static int physicsBodyCount;
static PhysicsHumanoid *physicsHumanoids;
static int physicsHumanoidCapacity;
static int physicsHumanoidCount;
static int *physicsGridHeads;
static int physicsGridHeadCapacity;
static PhysicsSpatialEntry *physicsGridEntries;
static int physicsGridEntryCapacity;
static int physicsGridEntryCount;
static int *physicsLargeBodies;
static int physicsLargeBodyCapacity;
static int physicsLargeBodyCount;
static int *physicsCandidates;
static int physicsCandidateCapacity;
static unsigned int physicsQueryStamp;
static bool physicsGridReady;
static bool physicsGridFailureReported;

static const float physicsGridCellSize = 16.0f;
static const int physicsGridMaxCellsPerBody = 4096;

static float component(Vector3 value, int axis);
static void set_component(Vector3 *value, int axis, float componentValue);

static bool reserve_instances(int needed)
{
    if (needed <= physicsInstanceCapacity) return true;

    int capacity = physicsInstanceCapacity ? physicsInstanceCapacity : 256;
    while (capacity < needed)
    {
        if (capacity > 1073741823)
        {
            capacity = needed;
            break;
        }
        capacity *= 2;
    }

    Instance **instances = realloc(physicsInstances, (size_t)capacity * sizeof(*instances));
    if (!instances) return false;
    physicsInstances = instances;
    physicsInstanceCapacity = capacity;
    return true;
}

static bool reserve_bodies(int needed)
{
    if (needed <= physicsBodyCapacity) return true;

    int capacity = physicsBodyCapacity ? physicsBodyCapacity : 256;
    while (capacity < needed)
    {
        if (capacity > 1073741823)
        {
            capacity = needed;
            break;
        }
        capacity *= 2;
    }

    PhysicsBody *bodies = realloc(physicsBodies, (size_t)capacity * sizeof(*bodies));
    if (!bodies) return false;
    physicsBodies = bodies;
    physicsBodyCapacity = capacity;
    return true;
}

static bool reserve_humanoids(int needed)
{
    if (needed <= physicsHumanoidCapacity) return true;

    int capacity = physicsHumanoidCapacity ? physicsHumanoidCapacity : 16;
    while (capacity < needed)
    {
        if (capacity > 1073741823)
        {
            capacity = needed;
            break;
        }
        capacity *= 2;
    }

    PhysicsHumanoid *humanoids = realloc(
        physicsHumanoids, (size_t)capacity * sizeof(*humanoids));
    if (!humanoids) return false;
    physicsHumanoids = humanoids;
    physicsHumanoidCapacity = capacity;
    return true;
}

static bool reserve_ints(int **buffer, int *capacity, int needed)
{
    if (needed <= *capacity) return true;

    int newCapacity = *capacity ? *capacity : 256;
    while (newCapacity < needed)
    {
        if (newCapacity > INT_MAX / 2)
        {
            newCapacity = needed;
            break;
        }
        newCapacity *= 2;
    }

    int *newBuffer = realloc(*buffer, (size_t)newCapacity * sizeof(*newBuffer));
    if (!newBuffer) return false;
    *buffer = newBuffer;
    *capacity = newCapacity;
    return true;
}

static bool reserve_grid_entries(int needed)
{
    if (needed <= physicsGridEntryCapacity) return true;

    int newCapacity = physicsGridEntryCapacity ? physicsGridEntryCapacity : 1024;
    while (newCapacity < needed)
    {
        if (newCapacity > INT_MAX / 2)
        {
            newCapacity = needed;
            break;
        }
        newCapacity *= 2;
    }

    PhysicsSpatialEntry *newEntries = realloc(
        physicsGridEntries, (size_t)newCapacity * sizeof(*newEntries));
    if (!newEntries) return false;
    physicsGridEntries = newEntries;
    physicsGridEntryCapacity = newCapacity;
    return true;
}

static bool reserve_grid_heads(int needed)
{
    if (needed <= physicsGridHeadCapacity) return true;

    int newCapacity = physicsGridHeadCapacity ? physicsGridHeadCapacity : 1024;
    while (newCapacity < needed)
    {
        if (newCapacity > INT_MAX / 2) return false;
        newCapacity *= 2;
    }

    int *newHeads = realloc(
        physicsGridHeads, (size_t)newCapacity * sizeof(*newHeads));
    if (!newHeads) return false;
    physicsGridHeads = newHeads;
    physicsGridHeadCapacity = newCapacity;
    return true;
}

static int spatial_hash(int x, int y, int z)
{
    uint32_t hash = (uint32_t)x * 0x8da6b343u;
    hash ^= (uint32_t)y * 0xd8163841u;
    hash ^= (uint32_t)z * 0xcb1ab31fu;
    return (int)(hash & (uint32_t)(physicsGridHeadCapacity - 1));
}

static bool position_to_cell(float value, int *cell)
{
    if (!isfinite(value)) return false;
    double coordinate = floor((double)value / physicsGridCellSize);
    if (coordinate < INT_MIN || coordinate > INT_MAX) return false;
    *cell = (int)coordinate;
    return true;
}

static bool get_cell_bounds(
    PhysicsBox box,
    Vector3 displacement,
    int minimum[3],
    int maximum[3])
{
    for (int axis = 0; axis < 3; axis++)
    {
        float center = component(box.center, axis);
        float halfSize = component(box.halfSize, axis);
        float delta = component(displacement, axis);
        float min = center + fminf(0.0f, delta) - halfSize;
        float max = center + fmaxf(0.0f, delta) + halfSize;
        if (!position_to_cell(min, &minimum[axis]) ||
            !position_to_cell(max, &maximum[axis])) return false;
    }

    return true;
}

static bool cell_bounds_are_small(const int minimum[3], const int maximum[3])
{
    uint64_t cellCount = 1;
    for (int axis = 0; axis < 3; axis++)
    {
        uint64_t axisCount = (uint64_t)((int64_t)maximum[axis] - minimum[axis] + 1);
        if (axisCount == 0 || cellCount > physicsGridMaxCellsPerBody / axisCount)
            return false;
        cellCount *= axisCount;
    }
    return cellCount <= physicsGridMaxCellsPerBody;
}

static bool add_spatial_entry(int x, int y, int z, int bodyIndex)
{
    if (!reserve_grid_entries(physicsGridEntryCount + 1)) return false;

    int bucket = spatial_hash(x, y, z);
    physicsGridEntries[physicsGridEntryCount] = (PhysicsSpatialEntry){
        .x = x,
        .y = y,
        .z = z,
        .bodyIndex = bodyIndex,
        .next = physicsGridHeads[bucket]
    };
    physicsGridHeads[bucket] = physicsGridEntryCount++;
    return true;
}

static bool build_spatial_grid(
    PhysicsBody *bodies,
    int bodyCount,
    float gravity,
    float deltaTime)
{
    if (bodyCount > INT_MAX / 4) return false;
    int headCount = 1024;
    while (headCount < bodyCount * 4)
    {
        if (headCount > INT_MAX / 2) return false;
        headCount *= 2;
    }
    if (!reserve_grid_heads(headCount)) return false;
    memset(physicsGridHeads, 0xff, (size_t)physicsGridHeadCapacity * sizeof(*physicsGridHeads));
    physicsGridEntryCount = 0;
    physicsLargeBodyCount = 0;

    for (int i = 0; i < bodyCount; i++)
    {
        BasePart *part = bodies[i].part;
        if (!part->CanCollide) continue;

        Vector3 displacement = {
            part->Velocity.x * deltaTime,
            (part->Velocity.y - gravity * deltaTime) * deltaTime,
            part->Velocity.z * deltaTime
        };
        int minimum[3], maximum[3];
        if (!get_cell_bounds(bodies[i].box, displacement, minimum, maximum))
        {
            if (!reserve_ints(
                    &physicsLargeBodies, &physicsLargeBodyCapacity,
                    physicsLargeBodyCount + 1)) return false;
            physicsLargeBodies[physicsLargeBodyCount++] = i;
            continue;
        }
        if (!cell_bounds_are_small(minimum, maximum))
        {
            if (!reserve_ints(
                    &physicsLargeBodies, &physicsLargeBodyCapacity,
                    physicsLargeBodyCount + 1)) return false;
            physicsLargeBodies[physicsLargeBodyCount++] = i;
            continue;
        }

        for (int64_t x = minimum[0]; x <= maximum[0]; x++)
        {
            for (int64_t y = minimum[1]; y <= maximum[1]; y++)
            {
                for (int64_t z = minimum[2]; z <= maximum[2]; z++)
                {
                    if (!add_spatial_entry((int)x, (int)y, (int)z, i)) return false;
                }
            }
        }
    }

    return true;
}

static bool add_candidate(PhysicsBody *bodies, int bodyIndex, int *candidateCount)
{
    if (bodies[bodyIndex].queryStamp == physicsQueryStamp) return true;
    if (!reserve_ints(
            &physicsCandidates, &physicsCandidateCapacity, *candidateCount + 1))
    {
        return false;
    }

    bodies[bodyIndex].queryStamp = physicsQueryStamp;
    physicsCandidates[(*candidateCount)++] = bodyIndex;
    return true;
}

static bool query_spatial_grid(
    PhysicsBody *bodies,
    int bodyCount,
    int bodyIndex,
    PhysicsBox box,
    int axis,
    float delta,
    int *candidateCount)
{
    Vector3 displacement = {0};
    set_component(&displacement, axis, delta);
    int minimum[3], maximum[3];
    *candidateCount = 0;
    if (!get_cell_bounds(box, displacement, minimum, maximum) ||
        !cell_bounds_are_small(minimum, maximum)) return false;

    physicsQueryStamp++;
    if (physicsQueryStamp == 0)
    {
        for (int i = 0; i < bodyCount; i++) bodies[i].queryStamp = 0;
        physicsQueryStamp = 1;
    }

    for (int64_t x = minimum[0]; x <= maximum[0]; x++)
    {
        for (int64_t y = minimum[1]; y <= maximum[1]; y++)
        {
            for (int64_t z = minimum[2]; z <= maximum[2]; z++)
            {
                int cellX = (int)x;
                int cellY = (int)y;
                int cellZ = (int)z;
                int bucket = spatial_hash(cellX, cellY, cellZ);
                for (int entryIndex = physicsGridHeads[bucket];
                     entryIndex >= 0;
                     entryIndex = physicsGridEntries[entryIndex].next)
                {
                    PhysicsSpatialEntry *entry = &physicsGridEntries[entryIndex];
                    if (entry->x == cellX && entry->y == cellY && entry->z == cellZ &&
                        entry->bodyIndex != bodyIndex &&
                        !add_candidate(bodies, entry->bodyIndex, candidateCount))
                    {
                        return false;
                    }
                }
            }
        }
    }

    for (int i = 0; i < physicsLargeBodyCount; i++)
    {
        int largeBodyIndex = physicsLargeBodies[i];
        if (largeBodyIndex != bodyIndex &&
            !add_candidate(bodies, largeBodyIndex, candidateCount))
        {
            return false;
        }
    }

    return true;
}

static bool collect_instances(Instance *parent)
{
    if (!parent) return true;

    for (int i = 0; i < parent->childCount; i++)
    {
        Instance *child = parent->children[i];
        if (!child) continue;
        if (physicsInstanceCount == 2147483647 ||
            !reserve_instances(physicsInstanceCount + 1))
        {
            return false;
        }

        physicsInstances[physicsInstanceCount++] = child;
        if (!collect_instances(child)) return false;
    }

    return true;
}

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

static Humanoid *part_humanoid(
    BasePart *part,
    PhysicsHumanoid *humanoids,
    int humanoidCount)
{
    Instance *ancestor = part->pvinstance.instance.Parent;
    while (ancestor)
    {
        for (int i = 0; i < humanoidCount; i++)
        {
            if (humanoids[i].model == ancestor) return humanoids[i].humanoid;
        }
        ancestor = ancestor->Parent;
    }

    return NULL;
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
    PhysicsBody *bodies,
    int bodyCount,
    int bodyIndex,
    int axis,
    float delta,
    Humanoid *owner)
{
    if (delta == 0.0f) return false;

    PhysicsBody *movingBody = &bodies[bodyIndex];
    BasePart *part = movingBody->part;
    PhysicsBox body = movingBody->box;
    float oldCenter = component(body.center, axis);
    float resolvedCenter = oldCenter + delta;
    float halfSize = component(body.halfSize, axis);

    if (part->CanCollide)
    {
        int candidateCount = 0;
        bool useGrid = physicsGridReady && query_spatial_grid(
            bodies, bodyCount, bodyIndex, body, axis, delta, &candidateCount);
        int iterations = useGrid ? candidateCount : bodyCount;
        for (int candidate = 0; candidate < iterations; candidate++)
        {
            int i = useGrid ? physicsCandidates[candidate] : candidate;
            PhysicsBody *obstacleBody = &bodies[i];
            BasePart *other = obstacleBody->part;
            if (i == bodyIndex || !other->CanCollide ||
                (owner && owner == obstacleBody->owner)) continue;

            PhysicsBox obstacle = obstacleBody->box;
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
    movingBody->box = part_box(part);
    return collided;
}

static void step_part(
    PhysicsBody *body,
    int bodyCount,
    int bodyIndex,
    float gravity,
    float deltaTime)
{
    BasePart *part = body->part;
    Humanoid *owner = body->owner;

    part->Velocity.y -= gravity*deltaTime;
    move_axis(body, bodyCount, bodyIndex, 0, part->Velocity.x*deltaTime, owner);
    move_axis(body, bodyCount, bodyIndex, 2, part->Velocity.z*deltaTime, owner);
    move_axis(body, bodyCount, bodyIndex, 1, part->Velocity.y*deltaTime, owner);
}

void Physics_Step(Workspace *workspace, float deltaTime)
{
    if (!workspace || !isfinite(deltaTime) || deltaTime <= 0.0f) return;

    physicsInstanceCount = 0;
    physicsBodyCount = 0;
    physicsHumanoidCount = 0;
    if (!collect_instances((Instance*)workspace))
    {
        fprintf(stderr, "Physics_Step: failed to grow descendant buffer\n");
        return;
    }

    if (physicsInstanceCount <= 0) return;

    for (int i = 0; i < physicsInstanceCount; i++)
    {
        if (strcmp(physicsInstances[i]->ClassName, "Humanoid")) continue;

        Humanoid *humanoid = (Humanoid*)physicsInstances[i];
        BasePart *root = Humanoid_GetRootPart(humanoid);
        humanoid->Grounded = false;
        if (root)
        {
            if (!reserve_humanoids(physicsHumanoidCount + 1))
            {
                fprintf(stderr, "Physics_Step: failed to grow humanoid buffer\n");
                return;
            }
            physicsHumanoids[physicsHumanoidCount++] = (PhysicsHumanoid){
                .humanoid = humanoid,
                .model = humanoid->instance.Parent,
                .root = root,
                .initialPosition = root->Position
            };
        }
    }

    for (int i = 0; i < physicsInstanceCount; i++)
    {
        Instance *instance = physicsInstances[i];
        if (!Instance_IsA(instance, "BasePart")) continue;
        if (!reserve_bodies(physicsBodyCount + 1))
        {
            fprintf(stderr, "Physics_Step: failed to grow body buffer\n");
            return;
        }

        BasePart *part = (BasePart*)instance;
        Humanoid *owner = part_humanoid(
            part, physicsHumanoids, physicsHumanoidCount);
        physicsBodies[physicsBodyCount++] = (PhysicsBody){
            .part = part,
            .owner = owner,
            .box = part_box(part),
            .simulate = !owner || Humanoid_GetRootPart(owner) == part,
            .queryStamp = 0
        };
    }

    float remaining = fminf(deltaTime, 0.1f);
    const float maxStep = 1.0f/60.0f;
    while (remaining > 0.0f)
    {
        float step = fminf(remaining, maxStep);
        physicsGridReady = build_spatial_grid(
            physicsBodies, physicsBodyCount, workspace->Gravity, step);
        if (!physicsGridReady && !physicsGridFailureReported)
        {
            fprintf(stderr, "Physics_Step: failed to build collision broad phase; using full scan\n");
            physicsGridFailureReported = true;
        }

        for (int i = 0; i < physicsBodyCount; i++)
        {
            PhysicsBody *body = &physicsBodies[i];
            if (body->part->Anchored)
            {
                body->part->Velocity = (Vector3){0};
                if (body->owner && body->simulate) body->owner->Grounded = true;
                continue;
            }
            if (!body->simulate) continue;
            step_part(physicsBodies, physicsBodyCount, i, workspace->Gravity, step);
        }
        remaining -= step;
    }

    for (int i = 0; i < physicsHumanoidCount; i++)
    {
        Vector3 delta = Vector3Subtract(
            physicsHumanoids[i].root->Position, physicsHumanoids[i].initialPosition);
        Humanoid_TranslateAssembly(physicsHumanoids[i].humanoid, delta);
    }
}
