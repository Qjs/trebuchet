#ifndef TREB_WORLD_PLACEMENT_H
#define TREB_WORLD_PLACEMENT_H

#include "world/island.h"

#include <stdbool.h>
#include <stdint.h>

#define PLACEMENT_MIN_DIST 120.0f
#define PLACEMENT_MAX_DIST 180.0f
#define PLACEMENT_MAX_SLOPE 0.25f
#define PLACEMENT_SPAWN_CLEARANCE 1.3f
#define PLACEMENT_DEFAULT_PAD 10.0f /* castle pad radius for the base keep */

typedef struct Placement {
    b3Vec3 castle_base; /* ground point under the castle center (on the flattened pad) */
    b3Vec3 treb_pos;    /* chassis spawn position */
    float treb_yaw;     /* faces the castle */
    float castle_radius; /* flattened pad radius around castle_base */
} Placement;

/* Picks the castle site (highest land >= 30 m from water), flattens a pad of pad_radius in island,
 * then picks a trebuchet site 120-180 m away on gentle land. Deterministic per seed. */
bool placement_choose(Island *island, uint32_t seed, float pad_radius, Placement *out);

#endif
