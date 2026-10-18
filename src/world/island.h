#ifndef TREB_WORLD_ISLAND_H
#define TREB_WORLD_ISLAND_H

#include "physics/physics.h"

#include <stdbool.h>
#include <stdint.h>

typedef struct IslandParams {
    uint32_t seed;
    int grid_n;        /* grid points per side */
    float size_m;      /* world size of the square grid */
    float height_m;    /* height of normalized elevation 1.0 */
    int smooth_passes; /* 3x3 box blur passes over the Voronoi samples */
} IslandParams;

/* Square height grid centered on the world origin. heights[iz * grid_n + ix]. */
typedef struct Island {
    IslandParams params;
    float *heights;
    float spacing;
    float origin_x; /* world x of column 0 */
    float origin_z; /* world z of row 0 */
    float sea_level;
} Island;

IslandParams island_default_params(uint32_t seed);
bool island_generate(Island *out, const IslandParams *p);
/* A flat plateau at height inside the square, falling to the seabed over its outer rim_m. */
bool island_make_flat(Island *out, int grid_n, float size_m, float height, float rim_m);
void island_free(Island *island);

float island_grid_height(const Island *is, int ix, int iz);
b3Vec3 island_grid_pos(const Island *is, int ix, int iz);
float island_height_at(const Island *is, float x, float z);
bool island_is_land(const Island *is, float x, float z);
void island_flatten_pad(Island *is, float x, float z, float radius, float height);
TerrainDesc island_terrain_desc(const Island *is);
/* Minimap texture coordinates in [0,1] (u along +x, v along +z); grid points land on texel centers. */
void island_map_uv(const Island *is, float x, float z, float *u, float *v);

#endif
