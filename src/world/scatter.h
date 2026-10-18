#ifndef TREB_WORLD_SCATTER_H
#define TREB_WORLD_SCATTER_H

#include "physics/physics.h"
#include "world/island.h"
#include "world/placement.h"

#include <stdbool.h>
#include <stdint.h>

#define SCATTER_MAX_STONES 32
#define SCATTER_MAX_TREES 128
#define SCATTER_MIN_STONES 6
#define SCATTER_MAX_CACHES 8

#define TREE_TRUNK_RADIUS 0.35f
#define TREE_TRUNK_HEIGHT 3.0f
#define TREE_CANOPY_RADIUS 1.8f

typedef struct ScatterStone {
    b3Vec3 pos; /* ground point under the stone */
    float mass;
} ScatterStone;

typedef struct ScatterTree {
    b3Vec3 pos; /* ground point at the trunk base */
    float scale;
} ScatterTree;

/* Hidden Scrap cache: a crate off the direct route, opened with E. */
typedef struct ScatterCache {
    b3Vec3 pos; /* ground point under the crate */
} ScatterCache;

typedef struct Scatter {
    ScatterStone stones[SCATTER_MAX_STONES];
    int stone_count;
    ScatterTree trees[SCATTER_MAX_TREES];
    int tree_count;
    ScatterCache caches[SCATTER_MAX_CACHES];
    int cache_count;
} Scatter;

/* Deterministic per seed. Caches are optional (an island may get fewer than RUN_CACHE_COUNT). False if fewer than SCATTER_MIN_STONES stones fit (unplayable island). */
bool scatter_generate(const Island *is, const Placement *pl, uint32_t seed, Scatter *out);
/* One static body with a capsule per trunk (radius TREE_TRUNK_RADIUS * scale, height TREE_TRUNK_HEIGHT * scale). */
void scatter_create_tree_bodies(const Scatter *s, Physics *p);
/* Nearest stone with horizontal distance <= radius from center, or -1. */
int scatter_nearest_stone(const Scatter *s, b3Vec3 center, float radius);
/* Removes stones[i] (order not preserved: swap with last). */
void scatter_remove_stone(Scatter *s, int i);
int scatter_nearest_cache(const Scatter *s, b3Vec3 center, float radius);
void scatter_remove_cache(Scatter *s, int i);

#endif
