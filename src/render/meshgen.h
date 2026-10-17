#ifndef TREB_RENDER_MESHGEN_H
#define TREB_RENDER_MESHGEN_H

#include "render/renderer.h"
#include "world/island.h"
#include "world/scatter.h"

/* All functions return malloc'd vertex arrays (flat-shaded triangles); caller frees. */
Vertex *meshgen_cube(int *count);                        /* [-1,1]^3, white */
Vertex *meshgen_cylinder(int sides, int *count);         /* axis y, radius 1, y in [-1,1], white */
Vertex *meshgen_sphere(int slices, int stacks, int *count); /* radius 1, white */
Vertex *meshgen_terrain(const Island *is, int *count);   /* colored by height band */
/* Trees and bushes baked in world space; NULL with *count = 0 on allocation failure. */
Vertex *meshgen_scatter(const Scatter *s, int *count);
Vertex *meshgen_water(float half_size, float y, int *count);

/* Terrain color for a height in meters (sand, grass, rock, snow bands); shared with the minimap. */
b3Vec3 meshgen_band_color(float h);

#endif
