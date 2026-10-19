#include "world/castle_genome.h"

#include "core/rng.h"
#include "world/castle.h"

#include <math.h>

#define TREB_MUT_LABEL(id, label, weight, kind) label,
const char *const CASTLE_MUTATION_LABELS[MUT_COUNT] = {TREB_CASTLE_MUTATIONS(TREB_MUT_LABEL)};
#undef TREB_MUT_LABEL

#define TREB_MUT_WEIGHT(id, label, weight, kind) weight,
static const int MUTATION_WEIGHTS[MUT_COUNT] = {TREB_CASTLE_MUTATIONS(TREB_MUT_WEIGHT)};
#undef TREB_MUT_WEIGHT

enum { FLAIR, ANATOMY, STRENGTH };
#define TREB_MUT_KIND(id, label, weight, kind) kind,
static const int MUTATION_KINDS[MUT_COUNT] = {TREB_CASTLE_MUTATIONS(TREB_MUT_KIND)};
#undef TREB_MUT_KIND

static const uint64_t CASTLE_GROW_SALT = 0xCA571E5ull;
static const float GRAVITY = 9.81f;
static const float MIN_SUPPORT_MARGIN = 0.3f; /* m; less than this is too twitchy to stand */

static float deg(float d) {
    return d * (B3_PI / 180.0f);
}

CastleGenome castle_genome_base(void) {
    return (CastleGenome){
        .stories = {{.half = {2.0f, 6.0f, 2.0f}, .density = 2.0f}},
        .story_count = 1,
        .crown_half = {3.0f, 1.0f, 3.0f},
        .crown_density = 4.0f,
    };
}

/* ---- Geometry ---- */

float castle_trunk_lift(const CastleGenome *g) {
    /* The splayed leg box's lowest corner sits LEG_HALF sin(splay) below its tip center: lift it clear. */
    float s = g->leg_splay;
    return g->legs > 0 ? g->leg_length * cosf(s) + CASTLE_LEG_HALF * sinf(s) + 0.02f : 0.0f;
}

float castle_story_y(const CastleGenome *g, int k) {
    float y = castle_trunk_lift(g);
    for (int j = 0; j < k; ++j) {
        y += 2.0f * g->stories[j].half.y;
    }
    return y + g->stories[k].half.y;
}

static float crown_y(const CastleGenome *g) {
    int top = g->story_count - 1;
    return castle_story_y(g, top) + g->stories[top].half.y + g->crown_half.y;
}

/* Leg i points (seen from above) at phi from +z toward +x: 3 legs at 0/120/240 deg, 4 at 45/135/... */
static float leg_phi(const CastleGenome *g, int i) {
    return g->legs == 3 ? (float)i * (2.0f * B3_PI / 3.0f) : 0.25f * B3_PI + (float)i * 0.5f * B3_PI;
}

void castle_leg_ends(const CastleGenome *g, int i, b3Vec3 *root, b3Vec3 *tip) {
    float phi = leg_phi(g, i);
    b3Vec3 h = {sinf(phi), 0.0f, cosf(phi)};
    float r0 = CASTLE_LEG_ATTACH * fminf(g->stories[0].half.x, g->stories[0].half.z);
    float lift = castle_trunk_lift(g);
    float s = g->leg_splay;
    *root = (b3Vec3){r0 * h.x, lift, r0 * h.z};
    b3Vec3 dir = {h.x * sinf(s), -cosf(s), h.z * sinf(s)};
    *tip = b3MulAdd(*root, g->leg_length, dir);
}

float castle_arm_root(const CastleGenome *g, const CastleArm *arm) {
    b3Vec3 half = g->stories[arm->story].half;
    float sx = fabsf(sinf(arm->yaw));
    float cz = fabsf(cosf(arm->yaw));
    float rx = sx > 1e-4f ? half.x / sx : 1e9f;
    float rz = cz > 1e-4f ? half.z / cz : 1e9f;
    return fminf(rx, rz);
}

void castle_arm_ends(const CastleGenome *g, const CastleArm *arm, b3Vec3 *start, b3Vec3 *tip) {
    b3Vec3 dir = {sinf(arm->yaw), 0.0f, cosf(arm->yaw)};
    if (arm->branch_of > 0) {
        *start = castle_arm_tip(g, &g->arms[arm->branch_of - 1]);
    } else {
        *start = b3MulSV(castle_arm_root(g, arm), dir);
        start->y = castle_story_y(g, arm->story);
    }
    *tip = b3MulAdd(*start, arm->length, dir);
}

b3Vec3 castle_arm_tip(const CastleGenome *g, const CastleArm *arm) {
    b3Vec3 start;
    b3Vec3 tip;
    castle_arm_ends(g, arm, &start, &tip);
    return tip;
}

static float footing_height(const CastleGenome *g) {
    return (float)g->plinth_steps * CASTLE_PLINTH_STEP_HEIGHT;
}

void castle_bridge_turret(const CastleGenome *g, int b, b3Vec3 *base, int *blocks) {
    const CastleArm *a = &g->arms[g->bridges[b].arm];
    b3Vec3 tip = castle_arm_tip(g, a);
    float r = fmaxf(hypotf(tip.x, tip.z) + CASTLE_BRIDGE_SPAN, castle_plinth_reach(g) + CASTLE_TURRET_HALF + 0.5f);
    float footing = footing_height(g);
    int n = (int)floorf((footing + tip.y) / (2.0f * CASTLE_TURRET_HALF + 0.01f));
    *blocks = n < 1 ? 1 : n;
    *base = (b3Vec3){r * sinf(a->yaw), CASTLE_TURRET_HALF - footing, r * cosf(a->yaw)};
}

static void add_mass(float m, b3Vec3 at, float *mass, b3Vec3 *moment) {
    *mass += m;
    *moment = b3MulAdd(*moment, m, at);
}

void castle_keep_mass(const CastleGenome *g, float *mass, b3Vec3 *com) {
    float m = 0.0f;
    b3Vec3 mom = {0.0f, 0.0f, 0.0f};
    for (int k = 0; k < g->story_count; ++k) {
        b3Vec3 h = g->stories[k].half;
        add_mass(g->stories[k].density * 8.0f * h.x * h.y * h.z, (b3Vec3){0.0f, castle_story_y(g, k), 0.0f}, &m, &mom);
    }
    b3Vec3 c = g->crown_half;
    add_mass(g->crown_density * 8.0f * c.x * c.y * c.z, (b3Vec3){0.0f, crown_y(g), 0.0f}, &m, &mom);
    float leg_area = 4.0f * CASTLE_LEG_HALF * CASTLE_LEG_HALF;
    for (int i = 0; i < g->legs; ++i) {
        b3Vec3 root;
        b3Vec3 tip;
        castle_leg_ends(g, i, &root, &tip);
        add_mass(CASTLE_PART_DENSITY * leg_area * g->leg_length, b3Lerp(root, tip, 0.5f), &m, &mom);
    }
    float arm_area = 4.0f * CASTLE_ARM_HALF * CASTLE_ARM_HALF;
    for (int i = 0; i < g->arm_count; ++i) {
        const CastleArm *a = &g->arms[i];
        b3Vec3 start;
        b3Vec3 tip;
        castle_arm_ends(g, a, &start, &tip);
        add_mass(CASTLE_ARM_DENSITY * arm_area * a->length, b3Lerp(start, tip, 0.5f), &m, &mom);
        if (a->cw_mass > 0.0f) {
            b3Vec3 at = a->pendulum ? tip : (b3Vec3){tip.x, tip.y - CASTLE_ARM_HALF - CASTLE_CW_HALF, tip.z};
            add_mass(a->cw_mass, at, &m, &mom);
        }
    }
    *mass = m;
    *com = b3MulSV(1.0f / m, mom);
}

/* Support polygon seen from above (x, z), in angular order. */
static int support_polygon(const CastleGenome *g, float px[CASTLE_MAX_LEGS], float pz[CASTLE_MAX_LEGS]) {
    if (g->legs == 0) {
        float hx = g->stories[0].half.x;
        float hz = g->stories[0].half.z;
        static const float SX[4] = {-1.0f, 1.0f, 1.0f, -1.0f};
        static const float SZ[4] = {-1.0f, -1.0f, 1.0f, 1.0f};
        for (int i = 0; i < 4; ++i) {
            px[i] = SX[i] * hx;
            pz[i] = SZ[i] * hz;
        }
        return 4;
    }
    for (int i = 0; i < g->legs; ++i) {
        b3Vec3 root;
        b3Vec3 tip;
        castle_leg_ends(g, i, &root, &tip);
        px[i] = tip.x;
        pz[i] = tip.z;
    }
    return g->legs;
}

float castle_support_margin(const CastleGenome *g) {
    float px[CASTLE_MAX_LEGS];
    float pz[CASTLE_MAX_LEGS];
    int n = support_polygon(g, px, pz);
    float area = 0.0f;
    for (int i = 0; i < n; ++i) {
        int j = (i + 1) % n;
        area += px[i] * pz[j] - px[j] * pz[i];
    }
    float sign = area >= 0.0f ? 1.0f : -1.0f;
    float mass = 0.0f;
    b3Vec3 com;
    castle_keep_mass(g, &mass, &com);
    float d = 1e9f;
    for (int i = 0; i < n; ++i) {
        int j = (i + 1) % n;
        float ex = px[j] - px[i];
        float ez = pz[j] - pz[i];
        float len = sqrtf(ex * ex + ez * ez);
        float cross = ex * (com.z - pz[i]) - ez * (com.x - px[i]);
        d = fminf(d, sign * cross / len);
    }
    return d;
}

float castle_tipping_energy(const CastleGenome *g) {
    float d = castle_support_margin(g);
    if (d <= 0.0f) {
        return 0.0f;
    }
    float mass = 0.0f;
    b3Vec3 com;
    castle_keep_mass(g, &mass, &com);
    return mass * GRAVITY * (sqrtf(d * d + com.y * com.y) - com.y);
}

static int pendulum_count(const CastleGenome *g) {
    int n = 0;
    for (int i = 0; i < g->arm_count; ++i) {
        n += g->arms[i].cw_mass > 0.0f && g->arms[i].pendulum;
    }
    return n;
}

float castle_difficulty(const CastleGenome *g) {
    CastleGenome base = castle_genome_base();
    return castle_tipping_energy(g) / castle_tipping_energy(&base) +
           CASTLE_W_WALL * (float)(g->wall_courses * g->wall_segments) +
           CASTLE_W_BUTTRESS * (float)g->buttresses + CASTLE_W_PLINTH * (float)g->plinth_steps +
           CASTLE_W_PENDULUM * (float)pendulum_count(g) + CASTLE_W_BRIDGE * (float)g->bridge_count +
           (g->brittle_legs ? CASTLE_W_BRITTLE : 0.0f);
}

static float bottom_half_max(const CastleGenome *g) {
    return fmaxf(g->stories[0].half.x, g->stories[0].half.z);
}

/* Height a pendulum's chain and weight hang below its arm tip, m. */
static float pendulum_drop(const CastleArm *a) {
    return CASTLE_PENDULUM_LINK + (float)a->extra_links * CASTLE_CHAIN_LINK + 2.0f * CASTLE_CW_HALF;
}

/* Horizontal reach of the keep itself: stories, crown, leg tips, arm tips, swinging weights and turrets. */
static float keep_reach(const CastleGenome *g) {
    float r = fmaxf(g->crown_half.x, g->crown_half.z);
    for (int k = 0; k < g->story_count; ++k) {
        r = fmaxf(r, fmaxf(g->stories[k].half.x, g->stories[k].half.z));
    }
    for (int i = 0; i < g->legs; ++i) {
        b3Vec3 root;
        b3Vec3 tip;
        castle_leg_ends(g, i, &root, &tip);
        r = fmaxf(r, hypotf(tip.x, tip.z) + CASTLE_LEG_HALF);
    }
    for (int i = 0; i < g->arm_count; ++i) {
        const CastleArm *a = &g->arms[i];
        b3Vec3 tip = castle_arm_tip(g, a);
        float swing = a->pendulum ? pendulum_drop(a) : 0.0f;
        r = fmaxf(r, hypotf(tip.x, tip.z) + CASTLE_CW_HALF + swing);
    }
    for (int b = 0; b < g->bridge_count; ++b) {
        b3Vec3 base;
        int blocks;
        castle_bridge_turret(g, b, &base, &blocks);
        r = fmaxf(r, hypotf(base.x, base.z) + 1.5f * CASTLE_TURRET_HALF);
    }
    return r;
}

float castle_buttress_reach(const CastleGenome *g) {
    float hb = CASTLE_BUTTRESS_LENGTH * g->stories[0].half.y;
    return 0.02f + 2.0f * hb * sinf(CASTLE_BUTTRESS_LEAN) + 2.0f * CASTLE_BUTTRESS_HALF_T * cosf(CASTLE_BUTTRESS_LEAN);
}

float castle_plinth_margin(const CastleGenome *g) {
    float m = fmaxf(4.5f, castle_buttress_reach(g) + 0.3f);
    for (int i = 0; i < g->legs; ++i) {
        b3Vec3 root;
        b3Vec3 tip;
        castle_leg_ends(g, i, &root, &tip);
        m = fmaxf(m, hypotf(tip.x, tip.z) + 0.8f - bottom_half_max(g));
    }
    return m;
}

float castle_plinth_reach(const CastleGenome *g) {
    if (g->plinth_steps == 0) {
        return 0.0f;
    }
    return bottom_half_max(g) + castle_plinth_margin(g) + CASTLE_PLINTH_STEP_MARGIN * (float)(g->plinth_steps - 1);
}

float castle_wall_radius(const CastleGenome *g) {
    float inner = fmaxf(fmaxf(keep_reach(g), bottom_half_max(g) + castle_buttress_reach(g)), castle_plinth_reach(g));
    return inner + CASTLE_WALL_GAP;
}

float castle_footprint(const CastleGenome *g) {
    float r = fmaxf(keep_reach(g), castle_plinth_reach(g));
    if (g->buttresses > 0) {
        r = fmaxf(r, bottom_half_max(g) + castle_buttress_reach(g));
    }
    if (g->wall_courses > 0) {
        r = fmaxf(r, castle_wall_radius(g) + 1.1f);
    }
    return r;
}

/* ---- Growth ---- */

static void crown_on_top(CastleGenome *g) {
    b3Vec3 top = g->stories[g->story_count - 1].half;
    g->crown_half.x = top.x + 1.0f; /* keep the 1 m overhang */
    g->crown_half.z = top.z + 1.0f;
}

static int pick(Rng *rng, int n) {
    return (int)(rng_next_u32(rng) % (uint32_t)n);
}

/* No trunk arm on this story points this way yet. */
static bool yaw_free(const CastleGenome *g, int story, float yaw) {
    for (int i = 0; i < g->arm_count; ++i) {
        const CastleArm *a = &g->arms[i];
        if (a->branch_of == 0 && a->story == story && fabsf(remainderf(a->yaw - yaw, 2.0f * B3_PI)) < 0.1f) {
            return false;
        }
    }
    return true;
}

/* A random direction with no arm on this story (and, for a pair, none opposite); false when there is none. */
static bool pick_free_yaw(const CastleGenome *g, Rng *rng, int story, bool pair, float *yaw) {
    int start = pick(rng, 8);
    for (int k = 0; k < 8; ++k) {
        float y = (float)((start + k) % 8) * 0.25f * B3_PI;
        if (yaw_free(g, story, y) && (!pair || yaw_free(g, story, y + B3_PI))) {
            *yaw = y;
            return true;
        }
    }
    return false;
}

static bool arm_bridged(const CastleGenome *g, int i) {
    for (int b = 0; b < g->bridge_count; ++b) {
        if (g->bridges[b].arm == i) {
            return true;
        }
    }
    return false;
}

static bool pendulum_clears_ground(const CastleGenome *g, const CastleArm *a) {
    return castle_arm_tip(g, a).y - pendulum_drop(a) > 0.5f;
}

enum { ARM_ANY, ARM_BARE, ARM_RIGID_WEIGHT, ARM_PENDULUM, ARM_BRIDGEABLE };

/* The trunk arm opposite arm i (same story, yaw + pi) in the same state, or -1. Growth applied to an arm is
 * applied to its mirror too, so paired arms stay balanced. */
static int mirror_arm(const CastleGenome *g, int i) {
    const CastleArm *a = &g->arms[i];
    if (a->branch_of != 0) {
        return -1;
    }
    for (int k = 0; k < g->arm_count; ++k) {
        const CastleArm *b = &g->arms[k];
        if (k != i && b->branch_of == 0 && b->story == a->story && fabsf(b->length - a->length) < 1e-4f &&
            b->cw_mass == a->cw_mass && b->pendulum == a->pendulum && b->extra_links == a->extra_links &&
            arm_bridged(g, k) == arm_bridged(g, i) && fabsf(remainderf(b->yaw - a->yaw - B3_PI, 2.0f * B3_PI)) < 0.1f) {
            return k;
        }
    }
    return -1;
}

/* Index of a random arm matching want, or -1:
 * bare = no weight and no bridge; bridgeable = bare, on the trunk, low enough and not on another bridge's line. */
static int pick_arm(const CastleGenome *g, Rng *rng, int want) {
    if (g->arm_count == 0) {
        return -1;
    }
    int start = pick(rng, g->arm_count);
    for (int k = 0; k < g->arm_count; ++k) {
        int i = (start + k) % g->arm_count;
        const CastleArm *a = &g->arms[i];
        bool bare = a->cw_mass <= 0.0f && !arm_bridged(g, i);
        bool ok = want == ARM_ANY || (want == ARM_BARE && bare) ||
                  (want == ARM_RIGID_WEIGHT && a->cw_mass > 0.0f && !a->pendulum) ||
                  (want == ARM_PENDULUM && a->pendulum && a->extra_links < CASTLE_MAX_LINKS - 1);
        if (want == ARM_BRIDGEABLE) {
            ok = bare && a->branch_of == 0 &&
                 footing_height(g) + castle_arm_tip(g, a).y <= CASTLE_BRIDGE_MAX_HEIGHT;
            for (int b = 0; b < g->bridge_count && ok; ++b) {
                ok = fabsf(remainderf(g->arms[g->bridges[b].arm].yaw - a->yaw, 2.0f * B3_PI)) > 0.1f;
            }
        }
        if (ok) {
            return i;
        }
    }
    return -1;
}

/* Applies one mutation; false when it is at its cap or not possible on this genome. */
static bool mutate(CastleGenome *g, CastleMutation m, Rng *rng) {
    switch (m) {
    case MUT_EXTRA_STORY: {
        if (g->story_count >= CASTLE_MAX_STORIES) {
            return false;
        }
        CastleStory top = g->stories[g->story_count - 1];
        g->stories[g->story_count++] = (CastleStory){
            {top.half.x * CASTLE_STORY_TAPER, CASTLE_STORY_HALF_HEIGHT, top.half.z * CASTLE_STORY_TAPER}, top.density};
        crown_on_top(g);
        return true;
    }
    case MUT_WIDEN:
        if (g->stories[0].half.x * CASTLE_WIDEN_SCALE > CASTLE_MAX_KEEP_HALF) {
            return false;
        }
        for (int k = 0; k < g->story_count; ++k) {
            g->stories[k].half.x *= CASTLE_WIDEN_SCALE;
            g->stories[k].half.z *= CASTLE_WIDEN_SCALE;
        }
        crown_on_top(g);
        return true;
    case MUT_HEAVY_CROWN:
        if (g->crown_density * CASTLE_DENSITY_SCALE > CASTLE_MAX_CROWN_DENSITY) {
            return false;
        }
        g->crown_density *= CASTLE_DENSITY_SCALE;
        return true;
    case MUT_HEAVY_SHAFT:
        if (g->stories[0].density * CASTLE_DENSITY_SCALE > CASTLE_MAX_SHAFT_DENSITY) {
            return false;
        }
        for (int k = 0; k < g->story_count; ++k) {
            g->stories[k].density *= CASTLE_DENSITY_SCALE;
        }
        return true;
    case MUT_LEGS:
        if (g->legs >= CASTLE_MAX_LEGS || g->buttresses > 0) {
            return false;
        }
        if (g->legs == 0) {
            g->legs = 3;
            g->leg_length = CASTLE_LEG_LENGTH;
            g->leg_splay = deg(CASTLE_LEG_SPLAY_DEG);
        } else {
            g->legs = 4;
        }
        return true;
    case MUT_LONG_LEGS:
        if (g->legs == 0 || g->leg_length + CASTLE_LEG_STEP > CASTLE_MAX_LEG_LENGTH) {
            return false;
        }
        g->leg_length += CASTLE_LEG_STEP;
        return true;
    case MUT_WIDE_STANCE:
        if (g->legs == 0 || g->leg_splay + deg(CASTLE_SPLAY_STEP_DEG) > deg(CASTLE_MAX_SPLAY_DEG) + 1e-4f) {
            return false;
        }
        g->leg_splay += deg(CASTLE_SPLAY_STEP_DEG);
        return true;
    case MUT_ARM_PAIR: {
        if (g->arm_count + 2 > CASTLE_MAX_ARMS) {
            return false;
        }
        int story = pick(rng, g->story_count);
        float yaw = 0.0f;
        if (!pick_free_yaw(g, rng, story, true, &yaw)) {
            return false;
        }
        g->arms[g->arm_count++] = (CastleArm){.story = story, .yaw = yaw, .length = CASTLE_ARM_LENGTH, .cw_mass = 0.0f, .pendulum = false};
        g->arms[g->arm_count++] = (CastleArm){.story = story, .yaw = yaw + B3_PI, .length = CASTLE_ARM_LENGTH, .cw_mass = 0.0f, .pendulum = false};
        return true;
    }
    case MUT_LOPSIDED_ARM: {
        if (g->arm_count >= CASTLE_MAX_ARMS) {
            return false;
        }
        int story = pick(rng, g->story_count);
        float yaw = 0.0f;
        if (!pick_free_yaw(g, rng, story, false, &yaw)) {
            return false;
        }
        g->arms[g->arm_count++] = (CastleArm){.story = story, .yaw = yaw, .length = CASTLE_ARM_LENGTH};
        return true;
    }
    case MUT_LONGER_ARM: {
        int i = pick_arm(g, rng, ARM_ANY);
        if (i < 0 || g->arms[i].length + CASTLE_ARM_STEP > CASTLE_MAX_ARM_LENGTH) {
            return false;
        }
        int j = mirror_arm(g, i);
        g->arms[i].length += CASTLE_ARM_STEP;
        if (j >= 0) {
            g->arms[j].length += CASTLE_ARM_STEP;
        }
        return true;
    }
    case MUT_COUNTERWEIGHT: {
        int i = pick_arm(g, rng, ARM_BARE);
        if (i < 0) {
            return false;
        }
        int j = mirror_arm(g, i);
        g->arms[i].cw_mass = CASTLE_CW_MASS;
        if (j >= 0) {
            g->arms[j].cw_mass = CASTLE_CW_MASS;
        }
        return true;
    }
    case MUT_PENDULUM: {
        int i = pick_arm(g, rng, ARM_RIGID_WEIGHT);
        if (i < 0) {
            return false;
        }
        int j = mirror_arm(g, i);
        g->arms[i].pendulum = true;
        if (j >= 0) {
            g->arms[j].pendulum = true;
        }
        return pendulum_clears_ground(g, &g->arms[i]);
    }
    case MUT_PENDULUM_LINK: {
        int i = pick_arm(g, rng, ARM_PENDULUM);
        if (i < 0) {
            return false;
        }
        int j = mirror_arm(g, i);
        ++g->arms[i].extra_links;
        if (j >= 0) {
            ++g->arms[j].extra_links;
        }
        return pendulum_clears_ground(g, &g->arms[i]);
    }
    case MUT_BRANCH_ARM: {
        int i = pick_arm(g, rng, ARM_ANY);
        if (i < 0 || g->arm_count >= CASTLE_MAX_ARMS || arm_bridged(g, i)) {
            return false;
        }
        float yaw = g->arms[i].yaw + (pick(rng, 2) ? 0.5f : -0.5f) * B3_PI;
        for (int k = 0; k < g->arm_count; ++k) {
            if (g->arms[k].branch_of == i + 1 && fabsf(remainderf(g->arms[k].yaw - yaw, 2.0f * B3_PI)) < 0.1f) {
                return false; /* that side already branches */
            }
        }
        g->arms[g->arm_count++] = (CastleArm){.story = g->arms[i].story, .yaw = yaw, .length = CASTLE_BRANCH_LENGTH,
                                              .branch_of = i + 1};
        return true;
    }
    case MUT_BRIDGE: {
        int i = pick_arm(g, rng, ARM_BRIDGEABLE);
        if (i < 0 || g->bridge_count >= CASTLE_MAX_BRIDGES) {
            return false;
        }
        g->bridges[g->bridge_count++] = (CastleBridge){i};
        return true;
    }
    case MUT_BRITTLE_LEGS:
        if (g->legs == 0 || g->brittle_legs) {
            return false;
        }
        g->brittle_legs = true;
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
        if (g->legs > 0 || g->buttresses >= CASTLE_MAX_BUTTRESSES) {
            return false;
        }
        ++g->buttresses;
        return true;
    case MUT_COUNT:
        break;
    }
    return false;
}

/* Weighted draw among the mutations of one kind. */
static CastleMutation pick_mutation(Rng *rng, int kind) {
    int total = 0;
    for (int i = 0; i < MUT_COUNT; ++i) {
        total += MUTATION_KINDS[i] == kind ? MUTATION_WEIGHTS[i] : 0;
    }
    int r = pick(rng, total);
    for (int i = 0; i < MUT_COUNT; ++i) {
        r -= MUTATION_KINDS[i] == kind ? MUTATION_WEIGHTS[i] : 0;
        if (r < 0) {
            return (CastleMutation)i;
        }
    }
    return MUT_WIDEN;
}

/* Applies m to a copy of g and keeps it when the result can stand, keeps its difficulty in [floor, hi] and
 * passes castle_stands. */
static bool try_mutation(CastleGenome *g, CastleMutation m, Rng *rng, float floor, float hi, CastleMutationLog *log) {
    CastleGenome cand = *g;
    if (!mutate(&cand, m, rng) || castle_support_margin(&cand) < MIN_SUPPORT_MARGIN) {
        return false;
    }
    float d = castle_difficulty(&cand);
    if (d < floor || d > hi || !castle_stands(&cand)) {
        return false;
    }
    *g = cand;
    if (log && log->count < CASTLE_LOG_MAX) {
        log->applied[log->count++] = m;
    }
    return true;
}

void castle_genome_grow(CastleGenome *g, int tier, uint32_t run_seed, CastleMutationLog *log) {
    if (log) {
        log->count = 0;
    }
    float lo = 1.0f + CASTLE_BAND_LO * (float)(tier - 1);
    float hi = lo + CASTLE_BAND_WIDTH;
    Rng rng;
    rng_seed(&rng, (uint64_t)run_seed ^ CASTLE_GROW_SALT ^ (uint64_t)tier);
    /* Spectacle first: visible changes, checked against the band's top and stability. Then the wall grows. Then
     * strength draws until the band is reached. No step leaves the castle easier than it started the tier. */
    float floor = castle_difficulty(g);
    int spectacle = CASTLE_SPECTACLE_BASE + (tier > 2 ? (tier - 2) / CASTLE_SPECTACLE_EVERY : 0);
    spectacle = spectacle < CASTLE_SPECTACLE_MAX ? spectacle : CASTLE_SPECTACLE_MAX;
    int walls = CASTLE_WALL_COURSES_MIN + pick(&rng, CASTLE_WALL_COURSES_MAX - CASTLE_WALL_COURSES_MIN + 1);
    int shown = 0;
    int spectacle_tries = 0;
    int wall_tries = 0;
    int applied = 0;
    for (int a = 0; a < CASTLE_GROW_ATTEMPTS && applied < CASTLE_MUTATIONS_PER_TIER; ++a) {
        CastleMutation m;
        bool showing = shown < spectacle && spectacle_tries < CASTLE_GROW_ATTEMPTS / 3; /* then give up on it */
        if (showing) {
            bool flair = shown == 0 || rng_next_f32(&rng) < CASTLE_FLAIR_SHARE;
            m = pick_mutation(&rng, flair ? FLAIR : ANATOMY);
        } else if (walls > 0 && wall_tries < 3 && g->wall_courses < CASTLE_MAX_COURSES) {
            m = MUT_WALL_COURSE;
        } else if (castle_difficulty(g) >= lo) {
            break;
        } else {
            m = pick_mutation(&rng, STRENGTH);
        }
        if (!try_mutation(g, m, &rng, floor, hi, log)) {
            spectacle_tries += showing;
            wall_tries += !showing && m == MUT_WALL_COURSE;
            continue;
        }
        ++applied;
        if (showing) {
            ++shown;
        } else if (m == MUT_WALL_COURSE) {
            --walls;
        }
    }
}
