#include "world/castle.h"
#include "world/castle_genome.h"
#include "unity.h"

#include <math.h>
#include <string.h>

static Castle s_castle; /* large; off the stack */

static void settle(Physics *p, Castle *c, float seconds) {
    int n = (int)(seconds / PHYSICS_DT + 0.5f);
    for (int i = 0; i < n; ++i) {
        physics_step(p, PHYSICS_DT);
        castle_update(c);
    }
}

static void build_flat(Physics *p, const CastleGenome *g) {
    physics_init(p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(p, 400.0f));
    castle_build(&s_castle, p, g, (b3Vec3){0.0f, 0.0f, 0.0f}, 0.0f);
}

/* Fires a stone of mass kg from 4 m away so it strikes at `hit` travelling along dir. */
static void fire_at(Physics *p, b3Vec3 hit, b3Vec3 dir, float speed, float mass) {
    b3BodyDef bd = b3DefaultBodyDef();
    bd.type = b3_dynamicBody;
    bd.position = b3MulAdd(hit, -4.0f, dir);
    bd.linearVelocity = b3MulSV(speed, dir);
    bd.isBullet = true;
    b3BodyId stone = b3CreateBody(p->world, &bd);
    b3ShapeDef sd = b3DefaultShapeDef();
    sd.density = 2400.0f;
    b3Sphere sphere = {{0.0f, 0.0f, 0.0f}, cbrtf(3.0f * mass / (4.0f * B3_PI * 2400.0f))};
    b3CreateSphereShape(stone, &sd, &sphere);
}

void test_castle_genome_base_is_todays_keep(void) {
    CastleGenome g = castle_genome_base();
    TEST_ASSERT_EQUAL_INT(1, g.story_count);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, g.stories[0].half.x);
    TEST_ASSERT_EQUAL_FLOAT(6.0f, g.stories[0].half.y);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, g.stories[0].density);
    TEST_ASSERT_EQUAL_FLOAT(3.0f, g.crown_half.x);
    TEST_ASSERT_EQUAL_FLOAT(4.0f, g.crown_density);
    TEST_ASSERT_EQUAL_INT(0, g.legs + g.arm_count + g.plinth_steps + g.wall_courses + g.buttresses);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 1.0f, castle_difficulty(&g));
}

void test_castle_tipping_energy_hand_calc(void) {
    /* Shaft 4x12x4 at density 2 = 384 kg, crown 6x2x6 at density 4 = 288 kg: M = 672 kg,
     * COM height (384*6 + 288*13) / 672 = 9 m, edge 2 m: E = 672 * 9.81 * (sqrt(85) - 9). */
    CastleGenome g = castle_genome_base();
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 672.0f * 9.81f * (sqrtf(85.0f) - 9.0f), castle_tipping_energy(&g));
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 2.0f, castle_support_margin(&g));
}

void test_castle_three_legs_support_triangle(void) {
    /* Leg tips sit on a circle of radius R = 0.9 * 2 + L sin(splay); an equilateral triangle's edges are
     * R/2 from its center, where the symmetric keep's center of mass is. */
    CastleGenome g = castle_genome_base();
    g.legs = 3;
    g.leg_length = 3.0f;
    g.leg_splay = 20.0f * (B3_PI / 180.0f);
    float r = 0.9f * 2.0f + 3.0f * sinf(g.leg_splay);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.5f * r, castle_support_margin(&g));
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 3.0f * cosf(g.leg_splay) + CASTLE_LEG_HALF * sinf(g.leg_splay) + 0.02f,
                             castle_trunk_lift(&g));
    float mass = 0.0f;
    b3Vec3 com;
    castle_keep_mass(&g, &mass, &com);
    float d = 0.5f * r;
    TEST_ASSERT_FLOAT_WITHIN(1.0f, mass * 9.81f * (sqrtf(d * d + com.y * com.y) - com.y), castle_tipping_energy(&g));
}

void test_castle_counterweight_shifts_balance(void) {
    CastleGenome g = castle_genome_base();
    g.arms[0] = (CastleArm){0, 0.5f * B3_PI, 3.0f, CASTLE_CW_MASS, false}; /* out along +x */
    g.arm_count = 1;
    float mass = 0.0f;
    b3Vec3 com;
    castle_keep_mass(&g, &mass, &com);
    TEST_ASSERT_GREATER_THAN_FLOAT(0.5f, com.x);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 0.0f, com.z);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 2.0f - com.x, castle_support_margin(&g)); /* nearer the +x edge */
    CastleGenome base = castle_genome_base();
    TEST_ASSERT_LESS_THAN_FLOAT(castle_support_margin(&base), castle_support_margin(&g)); /* a weak side */
}

void test_castle_banner_rides_the_trunk(void) {
    Physics p;
    CastleGenome g = castle_genome_base();
    build_flat(&p, &g);
    int banners = 0;
    for (int i = 0; i < s_castle.block_count; ++i) {
        if (s_castle.blocks[i].kind == CASTLE_BANNER) {
            ++banners;
            TEST_ASSERT_TRUE(B3_ID_EQUALS(s_castle.blocks[i].body, s_castle.blocks[0].body));
        }
    }
    TEST_ASSERT_EQUAL_INT(2, banners);
    TEST_ASSERT_TRUE(B3_ID_EQUALS(s_castle.blocks[0].body, s_castle.blocks[1].body)); /* crown on the trunk */
    physics_shutdown(&p);
}

static void walls_side(float yaw, float *mean_x, float *mean_z) {
    Physics p;
    CastleGenome g = castle_genome_base();
    g.wall_courses = 1;
    g.wall_segments = 5;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 200.0f));
    castle_build(&s_castle, &p, &g, (b3Vec3){0.0f, 0.0f, 0.0f}, yaw);
    *mean_x = 0.0f;
    *mean_z = 0.0f;
    int n = 0;
    for (int i = 0; i < s_castle.block_count; ++i) {
        if (B3_ID_EQUALS(s_castle.blocks[i].body, s_castle.blocks[0].body)) {
            continue;
        }
        b3Vec3 pos = b3Body_GetPosition(s_castle.blocks[i].body);
        *mean_x += pos.x;
        *mean_z += pos.z;
        ++n;
    }
    TEST_ASSERT_EQUAL_INT(5, n);
    *mean_x /= (float)n;
    *mean_z /= (float)n;
    physics_shutdown(&p);
}

void test_castle_walls_face_the_spawn(void) {
    float x = 0.0f;
    float z = 0.0f;
    walls_side(0.0f, &x, &z); /* spawn -> castle along +z: the spawn is at -z */
    TEST_ASSERT_LESS_THAN_FLOAT(-5.0f, z);
    walls_side(0.5f * B3_PI, &x, &z); /* spawn -> castle along +x: the spawn is at -x */
    TEST_ASSERT_LESS_THAN_FLOAT(-5.0f, x);
}

void test_castle_grown_bodies_stand(void) {
    CastleGenome g = castle_genome_base();
    TEST_ASSERT_TRUE(castle_stands(&g));
    /* Solid foot with every outwork. */
    CastleGenome solid = castle_genome_base();
    solid.stories[1] = (CastleStory){{1.7f, 2.0f, 1.7f}, 2.0f};
    solid.story_count = 2;
    solid.crown_half = (b3Vec3){2.7f, 1.0f, 2.7f};
    solid.plinth_steps = CASTLE_MAX_PLINTH;
    solid.wall_courses = CASTLE_MAX_COURSES;
    solid.wall_segments = CASTLE_MAX_SEGMENTS;
    solid.buttresses = CASTLE_MAX_BUTTRESSES;
    TEST_ASSERT_TRUE(castle_stands(&solid));
    /* Four splayed legs, a weighted arm pair and a pendulum. */
    CastleGenome legged = castle_genome_base();
    legged.legs = 4;
    legged.leg_length = 5.0f;
    legged.leg_splay = 30.0f * (B3_PI / 180.0f);
    legged.arms[0] = (CastleArm){0, 0.0f, 3.0f, CASTLE_CW_MASS, false};
    legged.arms[1] = (CastleArm){0, B3_PI, 3.0f, CASTLE_CW_MASS, true};
    legged.arm_count = 2;
    TEST_ASSERT_TRUE(castle_stands(&legged));
    legged.brittle_legs = true;
    TEST_ASSERT_TRUE(castle_stands(&legged)); /* its own weight does not snap the welds */
}

void test_castle_brittle_leg_snaps_and_keep_falls(void) {
    CastleGenome g = castle_genome_base();
    g.legs = 3;
    g.leg_length = 4.0f;
    g.leg_splay = 20.0f * (B3_PI / 180.0f);
    g.brittle_legs = true;
    Physics p;
    build_flat(&p, &g);
    settle(&p, &s_castle, 1.0f);
    TEST_ASSERT_EQUAL_INT(0, s_castle.welds_broken);
    TEST_ASSERT_FALSE(castle_is_toppled(&s_castle));
    /* Leg 1 points at 120 deg (front right); hit it square at mid height. */
    b3Vec3 root;
    b3Vec3 tip;
    castle_leg_ends(&g, 1, &root, &tip);
    b3Vec3 mid = b3Lerp(root, tip, 0.5f);
    b3Vec3 dir = b3Normalize((b3Vec3){-mid.x, 0.0f, -mid.z});
    fire_at(&p, b3MulAdd(mid, -CASTLE_LEG_HALF, dir), dir, 40.0f, 400.0f);
    settle(&p, &s_castle, 4.0f);
    TEST_ASSERT_GREATER_THAN_INT(0, s_castle.welds_broken);
    TEST_ASSERT_TRUE(castle_is_toppled(&s_castle));
    physics_shutdown(&p);
}

void test_castle_pendulum_swings_when_hit(void) {
    CastleGenome g = castle_genome_base();
    g.arms[0] = (CastleArm){0, 0.5f * B3_PI, 3.0f, CASTLE_CW_MASS, true};
    g.arms[1] = (CastleArm){0, -0.5f * B3_PI, 3.0f, CASTLE_CW_MASS, false};
    g.arm_count = 2;
    Physics p;
    build_flat(&p, &g);
    settle(&p, &s_castle, 0.5f);
    b3BodyId bob = b3_nullBodyId;
    for (int i = 0; i < s_castle.block_count; ++i) {
        if (!B3_ID_EQUALS(s_castle.blocks[i].body, s_castle.blocks[0].body) && b3Body_GetType(s_castle.blocks[i].body) == b3_dynamicBody) {
            bob = s_castle.blocks[i].body;
        }
    }
    TEST_ASSERT_TRUE(B3_IS_NON_NULL(bob));
    b3Vec3 tip = castle_arm_tip(&g, &g.arms[0]);
    b3Vec3 weight = {tip.x, tip.y - CASTLE_PENDULUM_LINK - CASTLE_CW_HALF, tip.z};
    fire_at(&p, b3MulAdd(weight, -CASTLE_CW_HALF, b3Vec3_axisZ), b3Vec3_axisZ, 25.0f, 150.0f);
    float peak = 0.0f;
    for (int i = 0; i < 60; ++i) {
        physics_step(&p, PHYSICS_DT);
        peak = fmaxf(peak, b3Length(b3Body_GetAngularVelocity(bob)));
    }
    TEST_ASSERT_GREATER_THAN_FLOAT(0.3f, peak);
    physics_shutdown(&p);
}

static CastleGenome grown(uint32_t seed, int tier) {
    CastleGenome g = castle_genome_base();
    for (int t = 2; t <= tier; ++t) {
        castle_genome_grow(&g, t, seed, NULL);
    }
    return g;
}

void test_castle_growth_is_deterministic(void) {
    CastleGenome a = grown(11u, 3);
    CastleGenome b = grown(11u, 3);
    TEST_ASSERT_EQUAL_MEMORY(&a, &b, sizeof a);
    CastleGenome c = grown(12u, 3);
    TEST_ASSERT_TRUE(memcmp(&a, &c, sizeof a) != 0); /* another run seed grows another castle */
}

void test_castle_growth_follows_the_band_and_lineage(void) {
    static const uint32_t SEEDS[3] = {1u, 7u, 42u};
    for (int s = 0; s < 3; ++s) {
        CastleGenome g = castle_genome_base();
        for (int t = 2; t <= 6; ++t) {
            CastleGenome prev = g;
            CastleMutationLog log;
            castle_genome_grow(&g, t, SEEDS[s], &log);
            float d = castle_difficulty(&g);
            float lo = 1.0f + CASTLE_BAND_LO * (float)(t - 1);
            float hi = lo + CASTLE_BAND_WIDTH;
            TEST_ASSERT_TRUE(d <= hi + 1e-4f);
            TEST_ASSERT_TRUE(d >= lo - 1e-4f || d >= castle_difficulty(&prev)); /* band, or attempts ran out */
            TEST_ASSERT_GREATER_THAN_INT(0, log.count);
            /* Lineage: parts only accumulate. */
            TEST_ASSERT_TRUE(g.story_count >= prev.story_count && g.legs >= prev.legs && g.arm_count >= prev.arm_count);
            TEST_ASSERT_TRUE(g.stories[0].half.x >= prev.stories[0].half.x && g.leg_length >= prev.leg_length);
            TEST_ASSERT_TRUE(g.plinth_steps >= prev.plinth_steps && g.wall_courses >= prev.wall_courses);
            TEST_ASSERT_TRUE(g.buttresses >= prev.buttresses && (!prev.brittle_legs || g.brittle_legs));
            TEST_ASSERT_GREATER_THAN_FLOAT(0.0f, castle_support_margin(&g));
            TEST_ASSERT_TRUE(castle_stands(&g));
        }
    }
}

/* A strong descending stone on the crown's front face, over any wall: the success criterion must hold. */
static bool strong_crown_hit_topples(const CastleGenome *g) {
    Physics p;
    build_flat(&p, g);
    settle(&p, &s_castle, 0.5f);
    int top = g->story_count - 1;
    float footing = (float)g->plinth_steps * CASTLE_PLINTH_STEP_HEIGHT;
    float crown_y = footing + castle_story_y(g, top) + g->stories[top].half.y + g->crown_half.y;
    float a = 25.0f * (B3_PI / 180.0f);
    b3Vec3 dir = {0.0f, -sinf(a), cosf(a)};
    fire_at(&p, (b3Vec3){0.0f, crown_y, -g->crown_half.z}, dir, 40.0f, 400.0f);
    settle(&p, &s_castle, 6.0f);
    bool toppled = castle_is_toppled(&s_castle);
    physics_shutdown(&p);
    return toppled;
}

void test_castle_grown_tiers_can_be_toppled(void) {
    static const uint32_t SEEDS[3] = {1u, 7u, 42u};
    static const int TIERS[2] = {4, 6};
    for (int s = 0; s < 3; ++s) {
        for (int t = 0; t < 2; ++t) {
            CastleGenome g = grown(SEEDS[s], TIERS[t]);
            if (!strong_crown_hit_topples(&g)) {
                char msg[64];
                snprintf(msg, sizeof msg, "seed %u tier %d stood", SEEDS[s], TIERS[t]);
                TEST_FAIL_MESSAGE(msg);
            }
        }
    }
}
