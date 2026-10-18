#include "world/placement.h"

#include "core/rng.h"

#include <math.h>
#include <stdlib.h>

static const float CASTLE_COAST_CLEARANCE = 30.0f;
static const float LAND_MIN = 1.0f;
static const int TREB_CLEAR_CELLS = 2;
static const uint64_t PLACEMENT_SALT = 0x7EB0C4E7ull;

static bool land_height(const Island *is, float h) {
    return h > is->sea_level + LAND_MIN;
}

static bool clear_of_water(const Island *is, int ix, int iz, int r) {
    int n = is->params.grid_n;
    for (int dz = -r; dz <= r; ++dz) {
        for (int dx = -r; dx <= r; ++dx) {
            if (dx * dx + dz * dz > r * r) {
                continue;
            }
            int xx = ix + dx;
            int zz = iz + dz;
            if (xx < 0 || zz < 0 || xx >= n || zz >= n) {
                return false;
            }
            if (!land_height(is, island_grid_height(is, xx, zz))) {
                return false;
            }
        }
    }
    return true;
}

static float slope_at(const Island *is, int ix, int iz) {
    static const int OFFS[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    int n = is->params.grid_n;
    float h = island_grid_height(is, ix, iz);
    float worst = 0.0f;
    for (int k = 0; k < 4; ++k) {
        int xx = ix + OFFS[k][0];
        int zz = iz + OFFS[k][1];
        if (xx < 0 || zz < 0 || xx >= n || zz >= n) {
            continue;
        }
        worst = fmaxf(worst, fabsf(island_grid_height(is, xx, zz) - h) / is->spacing);
    }
    return worst;
}

bool placement_choose(Island *is, uint32_t seed, float pad_radius, Placement *out) {
    int n = is->params.grid_n;
    int clear_cells = (int)ceilf(CASTLE_COAST_CLEARANCE / is->spacing);

    int best = -1;
    float best_h = -1e9f;
    for (int iz = 0; iz < n; ++iz) {
        for (int ix = 0; ix < n; ++ix) {
            float h = island_grid_height(is, ix, iz);
            if (h > best_h && land_height(is, h) && clear_of_water(is, ix, iz, clear_cells)) {
                best = iz * n + ix;
                best_h = h;
            }
        }
    }
    if (best < 0) {
        return false;
    }
    b3Vec3 castle = island_grid_pos(is, best % n, best / n);
    island_flatten_pad(is, castle.x, castle.z, pad_radius, best_h);

    int *cands = malloc(sizeof(int) * (size_t)(n * n));
    if (!cands) {
        return false;
    }
    int count = 0;
    for (int iz = 0; iz < n; ++iz) {
        for (int ix = 0; ix < n; ++ix) {
            b3Vec3 g = island_grid_pos(is, ix, iz);
            float d = sqrtf((g.x - castle.x) * (g.x - castle.x) + (g.z - castle.z) * (g.z - castle.z));
            if (d < PLACEMENT_MIN_DIST || d > PLACEMENT_MAX_DIST) {
                continue;
            }
            if (!clear_of_water(is, ix, iz, TREB_CLEAR_CELLS) || slope_at(is, ix, iz) > PLACEMENT_MAX_SLOPE) {
                continue;
            }
            cands[count++] = iz * n + ix;
        }
    }
    if (count == 0) {
        free(cands);
        return false;
    }
    Rng rng;
    rng_seed(&rng, (uint64_t)seed ^ PLACEMENT_SALT);
    int pick = cands[rng_next_u32(&rng) % (uint32_t)count];
    free(cands);

    b3Vec3 tg = island_grid_pos(is, pick % n, pick / n);
    out->castle_base = (b3Vec3){castle.x, best_h, castle.z};
    out->treb_pos = (b3Vec3){tg.x, island_height_at(is, tg.x, tg.z) + PLACEMENT_SPAWN_CLEARANCE, tg.z};
    out->treb_yaw = atan2f(castle.x - tg.x, castle.z - tg.z);
    out->castle_radius = pad_radius;
    return true;
}
