#include "world/island.h"

#include <mapgenq/mg.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

static const float SEABED_DEPTH = 2.0f;
static const float LAND_MARGIN = 0.5f;
static const float PAD_BLEND = 6.0f;
static const float MIN_PEAK = 5.0f;
static const unsigned MAPGEN_SITES = 4000;
static const unsigned MAPGEN_RASTER = 64; /* raster output is unused; keep it cheap */

IslandParams island_default_params(uint32_t seed) {
    return (IslandParams){.seed = seed, .grid_n = 129, .size_m = 400.0f, .height_m = 40.0f, .smooth_passes = 4};
}

static void blur3(float *h, float *tmp, int n) {
    for (int z = 0; z < n; ++z) {
        for (int x = 0; x < n; ++x) {
            float sum = 0.0f;
            int count = 0;
            for (int dz = -1; dz <= 1; ++dz) {
                for (int dx = -1; dx <= 1; ++dx) {
                    int xx = x + dx;
                    int zz = z + dz;
                    if (xx < 0 || zz < 0 || xx >= n || zz >= n) {
                        continue;
                    }
                    sum += h[zz * n + xx];
                    ++count;
                }
            }
            tmp[z * n + x] = sum / (float)count;
        }
    }
    memcpy(h, tmp, sizeof(float) * (size_t)n * (size_t)n);
}

bool island_generate(Island *out, const IslandParams *p) {
    memset(out, 0, sizeof *out);
    if (p->grid_n < 2) {
        return false;
    }
    int n = p->grid_n;
    size_t count = (size_t)n * (size_t)n;
    float *h = malloc(count * sizeof(float));
    float *tmp = malloc(count * sizeof(float));
    if (!h || !tmp) {
        free(h);
        free(tmp);
        return false;
    }

    Map map;
    mg_map_init(&map);
    map.params.seed = p->seed;
    map.params.site_count = MAPGEN_SITES;
    map.params.raster_w = MAPGEN_RASTER;
    map.params.raster_h = MAPGEN_RASTER;
    mg_map_generate(&map);
    bool ok = mg_sample_heightmap(&map.graph, (u32)n, (u32)n, h);
    mg_map_free(&map);
    if (!ok) {
        free(h);
        free(tmp);
        return false;
    }

    for (int i = 0; i < p->smooth_passes; ++i) {
        blur3(h, tmp, n);
    }
    free(tmp);

    float peak = -1e9f;
    for (size_t i = 0; i < count; ++i) {
        h[i] = h[i] * p->height_m - SEABED_DEPTH;
        peak = fmaxf(peak, h[i]);
    }

    out->params = *p;
    out->heights = h;
    out->spacing = p->size_m / (float)(n - 1);
    out->origin_x = -0.5f * p->size_m;
    out->origin_z = -0.5f * p->size_m;
    out->sea_level = 0.0f;
    if (peak < MIN_PEAK) {
        island_free(out);
        return false;
    }
    return true;
}

bool island_make_flat(Island *out, int grid_n, float size_m, float height, float rim_m) {
    memset(out, 0, sizeof *out);
    if (grid_n < 2) {
        return false;
    }
    size_t count = (size_t)grid_n * (size_t)grid_n;
    float *h = malloc(count * sizeof(float));
    if (!h) {
        return false;
    }
    out->params = (IslandParams){.grid_n = grid_n, .size_m = size_m, .height_m = height};
    out->heights = h;
    out->spacing = size_m / (float)(grid_n - 1);
    out->origin_x = -0.5f * size_m;
    out->origin_z = -0.5f * size_m;
    out->sea_level = 0.0f;
    float inner = 0.5f * size_m - rim_m;
    for (int iz = 0; iz < grid_n; ++iz) {
        for (int ix = 0; ix < grid_n; ++ix) {
            float x = out->origin_x + (float)ix * out->spacing;
            float z = out->origin_z + (float)iz * out->spacing;
            float edge = fmaxf(fabsf(x), fabsf(z)) - inner; /* > 0 inside the rim */
            float t = edge <= 0.0f ? 0.0f : fminf(edge / rim_m, 1.0f);
            h[iz * grid_n + ix] = height + (-SEABED_DEPTH - height) * t;
        }
    }
    return true;
}

void island_free(Island *island) {
    free(island->heights);
    island->heights = NULL;
}

float island_grid_height(const Island *is, int ix, int iz) {
    return is->heights[iz * is->params.grid_n + ix];
}

b3Vec3 island_grid_pos(const Island *is, int ix, int iz) {
    return (b3Vec3){is->origin_x + (float)ix * is->spacing, island_grid_height(is, ix, iz),
                    is->origin_z + (float)iz * is->spacing};
}

float island_height_at(const Island *is, float x, float z) {
    int n = is->params.grid_n;
    float max_index = (float)(n - 1);
    float fx = fminf(fmaxf((x - is->origin_x) / is->spacing, 0.0f), max_index);
    float fz = fminf(fmaxf((z - is->origin_z) / is->spacing, 0.0f), max_index);
    int x0 = (int)fx;
    int z0 = (int)fz;
    if (x0 > n - 2) {
        x0 = n - 2;
    }
    if (z0 > n - 2) {
        z0 = n - 2;
    }
    float tx = fx - (float)x0;
    float tz = fz - (float)z0;
    float h00 = island_grid_height(is, x0, z0);
    float h10 = island_grid_height(is, x0 + 1, z0);
    float h01 = island_grid_height(is, x0, z0 + 1);
    float h11 = island_grid_height(is, x0 + 1, z0 + 1);
    float a = h00 + (h10 - h00) * tx;
    float b = h01 + (h11 - h01) * tx;
    return a + (b - a) * tz;
}

bool island_is_land(const Island *is, float x, float z) {
    return island_height_at(is, x, z) > is->sea_level + LAND_MARGIN;
}

void island_flatten_pad(Island *is, float x, float z, float radius, float height) {
    int n = is->params.grid_n;
    float reach = radius + PAD_BLEND;
    for (int iz = 0; iz < n; ++iz) {
        for (int ix = 0; ix < n; ++ix) {
            b3Vec3 g = island_grid_pos(is, ix, iz);
            float d = sqrtf((g.x - x) * (g.x - x) + (g.z - z) * (g.z - z));
            if (d >= reach) {
                continue;
            }
            float w = d <= radius ? 1.0f : 1.0f - (d - radius) / PAD_BLEND;
            float *h = &is->heights[iz * n + ix];
            *h += (height - *h) * w;
        }
    }
}

TerrainDesc island_terrain_desc(const Island *is) {
    return (TerrainDesc){
        .heights = is->heights,
        .count_x = is->params.grid_n,
        .count_z = is->params.grid_n,
        .spacing = is->spacing,
        .origin = {is->origin_x, 0.0f, is->origin_z},
        .min_height = -SEABED_DEPTH - 1.0f,
        .max_height = is->params.height_m + 1.0f,
    };
}

void island_map_uv(const Island *is, float x, float z, float *u, float *v) {
    float n = (float)is->params.grid_n;
    *u = ((x - is->origin_x) / is->spacing + 0.5f) / n;
    *v = ((z - is->origin_z) / is->spacing + 0.5f) / n;
}
