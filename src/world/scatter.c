#include "world/scatter.h"

#include "core/rng.h"
#include "world/run_tuning.h"

#include <math.h>
#include <stdlib.h>

static const uint64_t SCATTER_SALT = 0x5CA77E12ull;
static const int STONE_TARGET = 14;
static const int STONE_ATTEMPTS = 4000;
static const int TREE_TARGET = 80;
static const int TREE_ATTEMPTS = 6000;
static const uint64_t CACHE_SALT = 0xCAC4E5ull;
static const int CACHE_ATTEMPTS = 4000;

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

static float hdist(b3Vec3 a, b3Vec3 b) {
    return hypotf(a.x - b.x, a.z - b.z);
}

static float clampf(float v, float lo, float hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}

/* Horizontal distance from p to the segment a-b. */
static float segment_hdist(b3Vec3 p, b3Vec3 a, b3Vec3 b) {
    float dx = b.x - a.x;
    float dz = b.z - a.z;
    float len2 = dx * dx + dz * dz;
    float t = len2 > 0.0f ? clampf(((p.x - a.x) * dx + (p.z - a.z) * dz) / len2, 0.0f, 1.0f) : 0.0f;
    return hypotf(p.x - (a.x + t * dx), p.z - (a.z + t * dz));
}

/* BFS over walkable land from the grid point nearest the spawn. Caller frees. */
static uint8_t *reachable_mask(const Island *is, b3Vec3 start) {
    static const int OFFS[4][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1}};
    int n = is->params.grid_n;
    uint8_t *mask = calloc((size_t)n * (size_t)n, 1);
    int *queue = malloc((size_t)n * (size_t)n * sizeof(int));
    if (!mask || !queue) {
        free(mask);
        free(queue);
        return NULL;
    }
    int sx = (int)lroundf((start.x - is->origin_x) / is->spacing);
    int sz = (int)lroundf((start.z - is->origin_z) / is->spacing);
    sx = sx < 0 ? 0 : (sx >= n ? n - 1 : sx);
    sz = sz < 0 ? 0 : (sz >= n ? n - 1 : sz);
    int head = 0;
    int tail = 0;
    mask[sz * n + sx] = 1;
    queue[tail++] = sz * n + sx;
    while (head < tail) {
        int cur = queue[head++];
        int cx = cur % n;
        int cz = cur / n;
        for (int k = 0; k < 4; ++k) {
            int xx = cx + OFFS[k][0];
            int zz = cz + OFFS[k][1];
            if (xx < 0 || zz < 0 || xx >= n || zz >= n || mask[zz * n + xx]) {
                continue;
            }
            if (island_grid_height(is, xx, zz) > is->sea_level + 1.0f && slope_at(is, xx, zz) <= 0.35f) {
                mask[zz * n + xx] = 1;
                queue[tail++] = zz * n + xx;
            }
        }
    }
    free(queue);
    return mask;
}

/* Random point: grid point (ix, iz) plus a half-cell jitter, clamped to the grid. */
static b3Vec3 random_point(const Island *is, Rng *rng, int *ix, int *iz) {
    int n = is->params.grid_n;
    *ix = (int)(rng_next_u32(rng) % (uint32_t)n);
    *iz = (int)(rng_next_u32(rng) % (uint32_t)n);
    float jx = (rng_next_f32(rng) - 0.5f) * is->spacing;
    float jz = (rng_next_f32(rng) - 0.5f) * is->spacing;
    float max_x = is->origin_x + (float)(n - 1) * is->spacing;
    float max_z = is->origin_z + (float)(n - 1) * is->spacing;
    float x = clampf(is->origin_x + (float)*ix * is->spacing + jx, is->origin_x, max_x);
    float z = clampf(is->origin_z + (float)*iz * is->spacing + jz, is->origin_z, max_z);
    return (b3Vec3){x, island_height_at(is, x, z), z};
}

bool scatter_generate(const Island *is, const Placement *pl, uint32_t seed, Scatter *out) {
    *out = (Scatter){0};
    /* Bigger castles push everything out by how much their pad exceeds the base keep's. */
    float grow = fmaxf(0.0f, pl->castle_radius - PLACEMENT_DEFAULT_PAD);
    uint8_t *mask = reachable_mask(is, pl->treb_pos);
    if (!mask) {
        return false;
    }
    int n = is->params.grid_n;
    Rng rng;
    rng_seed(&rng, (uint64_t)seed ^ SCATTER_SALT);

    for (int a = 0; a < STONE_ATTEMPTS && out->stone_count < STONE_TARGET; ++a) {
        int ix;
        int iz;
        b3Vec3 p = random_point(is, &rng, &ix, &iz);
        float u1 = rng_next_f32(&rng);
        float u2 = rng_next_f32(&rng);
        if (!mask[iz * n + ix] || slope_at(is, ix, iz) > 0.25f || p.y <= is->sea_level + 1.0f) {
            continue;
        }
        if (hdist(p, pl->treb_pos) < 15.0f || hdist(p, pl->castle_base) < 15.0f + grow) {
            continue;
        }
        bool ok = true;
        for (int j = 0; j < out->stone_count && ok; ++j) {
            ok = hdist(p, out->stones[j].pos) >= 12.0f;
        }
        if (ok) {
            out->stones[out->stone_count++] = (ScatterStone){p, 60.0f + 340.0f * (u1 + u2) * 0.5f};
        }
    }

    for (int a = 0; a < TREE_ATTEMPTS && out->tree_count < TREE_TARGET; ++a) {
        int ix;
        int iz;
        b3Vec3 p = random_point(is, &rng, &ix, &iz);
        float scale = 0.8f + 0.5f * rng_next_f32(&rng);
        float h = island_grid_height(is, ix, iz);
        if (h < 1.5f || h >= 16.0f || slope_at(is, ix, iz) > 0.6f) {
            continue;
        }
        if (hdist(p, pl->castle_base) < 14.0f + grow || hdist(p, pl->treb_pos) < 10.0f) {
            continue;
        }
        bool ok = true;
        for (int j = 0; j < out->stone_count && ok; ++j) {
            ok = hdist(p, out->stones[j].pos) >= 4.0f;
        }
        for (int j = 0; j < out->tree_count && ok; ++j) {
            ok = hdist(p, out->trees[j].pos) >= 5.0f;
        }
        if (ok) {
            out->trees[out->tree_count++] = (ScatterTree){p, scale};
        }
    }

    /* Caches last, from their own stream, so stone and tree layouts do not depend on them. */
    Rng crng;
    rng_seed(&crng, (uint64_t)seed ^ CACHE_SALT);
    int target = RUN_CACHE_COUNT < SCATTER_MAX_CACHES ? RUN_CACHE_COUNT : SCATTER_MAX_CACHES;
    for (int a = 0; a < CACHE_ATTEMPTS && out->cache_count < target; ++a) {
        int ix;
        int iz;
        b3Vec3 p = random_point(is, &crng, &ix, &iz);
        if (!mask[iz * n + ix] || slope_at(is, ix, iz) > 0.25f || p.y <= is->sea_level + 1.0f) {
            continue;
        }
        if (hdist(p, pl->treb_pos) < 15.0f || hdist(p, pl->castle_base) < 15.0f + grow ||
            segment_hdist(p, pl->treb_pos, pl->castle_base) < RUN_CACHE_ROUTE_CLEARANCE) {
            continue;
        }
        bool ok = true;
        for (int j = 0; j < out->stone_count && ok; ++j) {
            ok = hdist(p, out->stones[j].pos) >= 6.0f;
        }
        for (int j = 0; j < out->tree_count && ok; ++j) {
            ok = hdist(p, out->trees[j].pos) >= 6.0f;
        }
        for (int j = 0; j < out->cache_count && ok; ++j) {
            ok = hdist(p, out->caches[j].pos) >= 6.0f;
        }
        if (ok) {
            out->caches[out->cache_count++] = (ScatterCache){p};
        }
    }

    free(mask);
    return out->stone_count >= SCATTER_MIN_STONES;
}

void scatter_create_tree_bodies(const Scatter *s, Physics *p) {
    if (s->tree_count == 0) {
        return;
    }
    b3BodyDef bd = b3DefaultBodyDef();
    b3BodyId body = b3CreateBody(p->world, &bd);
    b3ShapeDef sd = b3DefaultShapeDef();
    sd.baseMaterial.friction = 0.8f;
    for (int i = 0; i < s->tree_count; ++i) {
        const ScatterTree *t = &s->trees[i];
        float r = TREE_TRUNK_RADIUS * t->scale;
        b3Capsule cap = {
            .center1 = {t->pos.x, t->pos.y + r, t->pos.z},
            .center2 = {t->pos.x, t->pos.y + TREE_TRUNK_HEIGHT * t->scale - r, t->pos.z},
            .radius = r,
        };
        b3CreateCapsuleShape(body, &sd, &cap);
    }
}

int scatter_nearest_stone(const Scatter *s, b3Vec3 center, float radius) {
    int best = -1;
    float best_d = radius;
    for (int i = 0; i < s->stone_count; ++i) {
        float d = hdist(s->stones[i].pos, center);
        if (d <= best_d) {
            best_d = d;
            best = i;
        }
    }
    return best;
}

void scatter_remove_stone(Scatter *s, int i) {
    s->stones[i] = s->stones[s->stone_count - 1];
    --s->stone_count;
}

int scatter_nearest_cache(const Scatter *s, b3Vec3 center, float radius) {
    int best = -1;
    float best_d = radius;
    for (int i = 0; i < s->cache_count; ++i) {
        float d = hdist(s->caches[i].pos, center);
        if (d <= best_d) {
            best = i;
            best_d = d;
        }
    }
    return best;
}

void scatter_remove_cache(Scatter *s, int i) {
    if (i < 0 || i >= s->cache_count) {
        return;
    }
    s->caches[i] = s->caches[--s->cache_count];
}
