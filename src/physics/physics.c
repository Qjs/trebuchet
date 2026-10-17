#include "physics/physics.h"

#include <stdint.h>
#include <stdlib.h>

static const float TERRAIN_FRICTION = 0.9f;
static const int FLAT_GROUND_COUNT = 33;

void physics_init(Physics *p) {
    b3WorldDef wd = b3DefaultWorldDef();
    wd.gravity = (b3Vec3){0.0f, -9.81f, 0.0f};
    p->world = b3CreateWorld(&wd);
    p->terrain = b3_nullBodyId;
    p->terrain_data = NULL;
}

void physics_shutdown(Physics *p) {
    if (B3_IS_NON_NULL(p->world)) {
        b3DestroyWorld(p->world);
    }
    p->world = b3_nullWorldId;
    if (p->terrain_data) {
        b3DestroyHeightField(p->terrain_data);
        p->terrain_data = NULL;
    }
    p->terrain = b3_nullBodyId;
}

void physics_step(Physics *p, float dt) {
    b3World_Step(p->world, dt, PHYSICS_SUBSTEPS);
}

bool physics_create_terrain(Physics *p, const TerrainDesc *desc) {
    if (!desc->heights || desc->count_x < 2 || desc->count_z < 2 || p->terrain_data) {
        return false;
    }
    size_t cells = (size_t)(desc->count_x - 1) * (size_t)(desc->count_z - 1);
    uint8_t *materials = calloc(cells, 1);
    if (!materials) {
        return false;
    }
    b3HeightFieldDef def = {0};
    def.heights = (float *)desc->heights; /* Box3D copies; it does not write */
    def.materialIndices = materials;
    def.scale = (b3Vec3){desc->spacing, 1.0f, desc->spacing};
    def.countX = desc->count_x;
    def.countZ = desc->count_z;
    def.globalMinimumHeight = desc->min_height;
    def.globalMaximumHeight = desc->max_height;
    def.clockwiseWinding = false;
    p->terrain_data = b3CreateHeightField(&def);
    free(materials);
    if (!p->terrain_data) {
        return false;
    }

    b3BodyDef bd = b3DefaultBodyDef();
    bd.position = desc->origin;
    p->terrain = b3CreateBody(p->world, &bd);
    b3ShapeDef sd = b3DefaultShapeDef();
    sd.baseMaterial.friction = TERRAIN_FRICTION;
    b3CreateHeightFieldShape(p->terrain, &sd, p->terrain_data);
    return true;
}

bool physics_create_flat_ground(Physics *p, float size) {
    const int n = FLAT_GROUND_COUNT;
    float *heights = calloc((size_t)(n * n), sizeof(float));
    if (!heights) {
        return false;
    }
    TerrainDesc d = {.heights = heights,
                     .count_x = n,
                     .count_z = n,
                     .spacing = size / (float)(n - 1),
                     .origin = {-0.5f * size, 0.0f, -0.5f * size},
                     .min_height = -1.0f,
                     .max_height = 1.0f};
    bool ok = physics_create_terrain(p, &d);
    free(heights);
    return ok;
}

b3BodyId physics_create_box(Physics *p, b3Vec3 pos, b3Quat rot, b3Vec3 half, float density,
                            float friction, bool dynamic) {
    b3BodyDef bd = b3DefaultBodyDef();
    bd.type = dynamic ? b3_dynamicBody : b3_staticBody;
    bd.position = pos;
    bd.rotation = rot;
    b3BodyId id = b3CreateBody(p->world, &bd);
    physics_add_box_shape(id, b3Transform_identity, half, density, friction);
    return id;
}

void physics_add_box_shape(b3BodyId body, b3Transform local, b3Vec3 half, float density, float friction) {
    b3ShapeDef sd = b3DefaultShapeDef();
    sd.density = density;
    sd.baseMaterial.friction = friction;
    b3BoxHull box = b3MakeBoxHull(half.x, half.y, half.z);
    b3CreateTransformedHullShape(body, &sd, &box.base, local, (b3Vec3){1.0f, 1.0f, 1.0f});
}
