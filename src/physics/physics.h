#ifndef TREB_PHYSICS_PHYSICS_H
#define TREB_PHYSICS_PHYSICS_H

#include <box3d/box3d.h>
#include <stdbool.h>

#define PHYSICS_DT (1.0f / 60.0f)
#define PHYSICS_SUBSTEPS 4

typedef struct Physics {
    b3WorldId world;
    b3BodyId terrain;
    b3HeightFieldData *terrain_data; /* owned; must outlive the terrain shape */
} Physics;

/* Regular height grid. heights[z * count_x + x]; grid point (0,0) sits at origin,
 * columns advance along +x and rows along +z, both by spacing meters. */
typedef struct TerrainDesc {
    const float *heights;
    int count_x;
    int count_z;
    float spacing;
    b3Vec3 origin;
    float min_height;
    float max_height;
} TerrainDesc;

void physics_init(Physics *p);
void physics_shutdown(Physics *p);
void physics_step(Physics *p, float dt);

bool physics_create_terrain(Physics *p, const TerrainDesc *desc);
bool physics_create_flat_ground(Physics *p, float size);

b3BodyId physics_create_box(Physics *p, b3Vec3 pos, b3Quat rot, b3Vec3 half, float density,
                            float friction, bool dynamic);
/* Adds a box shape to an existing body, offset by local (for compound bodies). */
void physics_add_box_shape(b3BodyId body, b3Transform local, b3Vec3 half, float density, float friction);

#endif
