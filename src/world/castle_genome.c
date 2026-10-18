#include "world/castle_genome.h"

#include "core/rng.h"
#include "world/castle.h"

#include <math.h>

#define TREB_MUT_LABEL(id, label, weight) label,
const char *const CASTLE_MUTATION_LABELS[MUT_COUNT] = {TREB_CASTLE_MUTATIONS(TREB_MUT_LABEL)};
#undef TREB_MUT_LABEL

#define TREB_MUT_WEIGHT(id, label, weight) weight,
static const int MUTATION_WEIGHTS[MUT_COUNT] = {TREB_CASTLE_MUTATIONS(TREB_MUT_WEIGHT)};
#undef TREB_MUT_WEIGHT

static const uint64_t CASTLE_GROW_SALT = 0xCA571E5ull;
static const float GRAVITY = 9.81f;

CastleGenome castle_genome_base(void) {
    return (CastleGenome){
        .keep_half = {2.0f, 6.0f, 2.0f},
        .crown_half = {3.0f, 1.0f, 3.0f},
        .shaft_density = 2.0f,
        .crown_density = 4.0f,
    };
}

float castle_tipping_energy(const CastleGenome *g) {
    b3Vec3 k = g->keep_half;
    b3Vec3 c = g->crown_half;
    float ms = g->shaft_density * 8.0f * k.x * k.y * k.z;
    float mc = g->crown_density * 8.0f * c.x * c.y * c.z;
    float m = ms + mc;
    float h = (ms * k.y + mc * (2.0f * k.y + c.y)) / m;
    float e = fminf(k.x, k.z);
    return m * GRAVITY * (sqrtf(e * e + h * h) - h);
}

float castle_difficulty(const CastleGenome *g) {
    CastleGenome base = castle_genome_base();
    return castle_tipping_energy(g) / castle_tipping_energy(&base) +
           CASTLE_W_WALL * (float)(g->wall_courses * g->wall_segments) +
           CASTLE_W_BUTTRESS * (float)g->buttresses + CASTLE_W_PLINTH * (float)g->plinth_steps;
}

float castle_buttress_reach(const CastleGenome *g) {
    float hb = CASTLE_BUTTRESS_LENGTH * g->keep_half.y;
    return 0.02f + 2.0f * hb * sinf(CASTLE_BUTTRESS_LEAN) + 2.0f * CASTLE_BUTTRESS_HALF_T * cosf(CASTLE_BUTTRESS_LEAN);
}

float castle_plinth_margin(const CastleGenome *g) {
    return fmaxf(4.5f, castle_buttress_reach(g) + 0.3f);
}

float castle_plinth_reach(const CastleGenome *g) {
    if (g->plinth_steps == 0) {
        return 0.0f;
    }
    float k = fmaxf(g->keep_half.x, g->keep_half.z);
    return k + castle_plinth_margin(g) + CASTLE_PLINTH_STEP_MARGIN * (float)(g->plinth_steps - 1);
}

float castle_wall_radius(const CastleGenome *g) {
    float inner = fmaxf(fmaxf(g->keep_half.x, g->keep_half.z) + castle_buttress_reach(g), castle_plinth_reach(g));
    return inner + CASTLE_WALL_GAP;
}

float castle_footprint(const CastleGenome *g) {
    float r = fmaxf(fmaxf(g->keep_half.x, g->keep_half.z), fmaxf(g->crown_half.x, g->crown_half.z));
    r = fmaxf(r, castle_plinth_reach(g));
    if (g->buttresses > 0) {
        r = fmaxf(r, fmaxf(g->keep_half.x, g->keep_half.z) + castle_buttress_reach(g));
    }
    if (g->wall_courses > 0) {
        r = fmaxf(r, castle_wall_radius(g) + 1.1f);
    }
    return r;
}

/* Applies one mutation to a copy; false when it is at its cap or not yet possible. */
static bool mutate(CastleGenome *g, CastleMutation m) {
    switch (m) {
    case MUT_WIDEN:
        if (g->keep_half.x * CASTLE_WIDEN_SCALE > CASTLE_MAX_KEEP_HALF) {
            return false;
        }
        g->keep_half.x *= CASTLE_WIDEN_SCALE;
        g->keep_half.z *= CASTLE_WIDEN_SCALE;
        g->crown_half.x = g->keep_half.x + 1.0f; /* keep the 1 m overhang */
        g->crown_half.z = g->keep_half.z + 1.0f;
        return true;
    case MUT_TALLER:
        if (g->keep_half.y + CASTLE_TALLER_STEP > CASTLE_MAX_KEEP_HEIGHT) {
            return false;
        }
        g->keep_half.y += CASTLE_TALLER_STEP;
        return true;
    case MUT_HEAVY_CROWN:
        if (g->crown_density * CASTLE_DENSITY_SCALE > CASTLE_MAX_CROWN_DENSITY) {
            return false;
        }
        g->crown_density *= CASTLE_DENSITY_SCALE;
        return true;
    case MUT_HEAVY_SHAFT:
        if (g->shaft_density * CASTLE_DENSITY_SCALE > CASTLE_MAX_SHAFT_DENSITY) {
            return false;
        }
        g->shaft_density *= CASTLE_DENSITY_SCALE;
        return true;
    case MUT_PLINTH:
        if (g->plinth_steps >= CASTLE_MAX_PLINTH) {
            return false;
        }
        ++g->plinth_steps;
        return true;
    case MUT_WALL_COURSE:
        if (g->wall_courses >= CASTLE_MAX_COURSES) {
            return false;
        }
        if (g->wall_courses++ == 0) {
            g->wall_segments = CASTLE_FIRST_SEGMENTS;
        }
        return true;
    case MUT_WALL_SEGMENT:
        if (g->wall_courses == 0 || g->wall_segments >= CASTLE_MAX_SEGMENTS) {
            return false;
        }
        ++g->wall_segments;
        return true;
    case MUT_BUTTRESS:
        if (g->buttresses >= CASTLE_MAX_BUTTRESSES) {
            return false;
        }
        ++g->buttresses;
        return true;
    case MUT_COUNT:
        break;
    }
    return false;
}

static CastleMutation pick_mutation(Rng *rng) {
    int total = 0;
    for (int i = 0; i < MUT_COUNT; ++i) {
        total += MUTATION_WEIGHTS[i];
    }
    int r = (int)(rng_next_u32(rng) % (uint32_t)total);
    for (int i = 0; i < MUT_COUNT; ++i) {
        r -= MUTATION_WEIGHTS[i];
        if (r < 0) {
            return (CastleMutation)i;
        }
    }
    return MUT_WIDEN;
}

void castle_genome_grow(CastleGenome *g, int tier, uint32_t run_seed, CastleMutationLog *log) {
    if (log) {
        log->count = 0;
    }
    float lo = 1.0f + CASTLE_BAND_LO * (float)(tier - 1);
    float hi = 1.0f + CASTLE_BAND_HI * (float)(tier - 1);
    Rng rng;
    rng_seed(&rng, (uint64_t)run_seed ^ CASTLE_GROW_SALT ^ (uint64_t)tier);
    for (int a = 0; a < CASTLE_GROW_ATTEMPTS && castle_difficulty(g) < lo; ++a) {
        CastleMutation m = pick_mutation(&rng);
        CastleGenome cand = *g;
        if (!mutate(&cand, m) || castle_difficulty(&cand) > hi || !castle_stands(&cand)) {
            continue;
        }
        *g = cand;
        if (log && log->count < CASTLE_LOG_MAX) {
            log->applied[log->count++] = m;
        }
    }
}
