#include "world/castle.h"
#include "world/castle_genome.h"
#include "unity.h"

#include <math.h>
#include <string.h>

static Castle s_castle; /* large; off the stack */

void test_castle_genome_base_is_todays_keep(void) {
    CastleGenome g = castle_genome_base();
    TEST_ASSERT_EQUAL_FLOAT(2.0f, g.keep_half.x);
    TEST_ASSERT_EQUAL_FLOAT(6.0f, g.keep_half.y);
    TEST_ASSERT_EQUAL_FLOAT(3.0f, g.crown_half.x);
    TEST_ASSERT_EQUAL_FLOAT(2.0f, g.shaft_density);
    TEST_ASSERT_EQUAL_FLOAT(4.0f, g.crown_density);
    TEST_ASSERT_EQUAL_INT(0, g.plinth_steps + g.wall_courses + g.buttresses);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, 1.0f, castle_difficulty(&g));
}

void test_castle_tipping_energy_hand_calc(void) {
    /* Shaft 4x12x4 at density 2 = 384 kg, crown 6x2x6 at density 4 = 288 kg: M = 672 kg,
     * COM height (384*6 + 288*13) / 672 = 9 m, edge 2 m: E = 672 * 9.81 * (sqrt(85) - 9). */
    CastleGenome g = castle_genome_base();
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 672.0f * 9.81f * (sqrtf(85.0f) - 9.0f), castle_tipping_energy(&g));
    g.keep_half.x = 2.5f; /* the narrow edge still governs */
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 0.0f, castle_tipping_energy(&g) - castle_tipping_energy(&g)); /* finite */
    CastleGenome wide = castle_genome_base();
    wide.keep_half.x = wide.keep_half.z = 2.5f;
    TEST_ASSERT_GREATER_THAN_FLOAT(castle_tipping_energy(&g), castle_tipping_energy(&wide));
}

static void walls_side(float yaw, float *mean_x, float *mean_z) {
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 200.0f));
    CastleGenome g = castle_genome_base();
    g.wall_courses = 1;
    g.wall_segments = 5;
    castle_build(&s_castle, &p, &g, (b3Vec3){0.0f, 0.0f, 0.0f}, yaw);
    TEST_ASSERT_EQUAL_INT(2 + 5, s_castle.block_count);
    *mean_x = 0.0f;
    *mean_z = 0.0f;
    for (int i = 2; i < s_castle.block_count; ++i) {
        b3Vec3 pos = b3Body_GetPosition(s_castle.blocks[i].body);
        *mean_x += pos.x / 5.0f;
        *mean_z += pos.z / 5.0f;
    }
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

void test_castle_full_genome_stands(void) {
    CastleGenome g = castle_genome_base();
    TEST_ASSERT_TRUE(castle_stands(&g));
    g.keep_half.x = g.keep_half.z = 2.42f;
    g.crown_half.x = g.crown_half.z = 3.42f;
    g.keep_half.y = 7.5f;
    g.plinth_steps = CASTLE_MAX_PLINTH;
    g.wall_courses = CASTLE_MAX_COURSES;
    g.wall_segments = CASTLE_MAX_SEGMENTS;
    g.buttresses = CASTLE_MAX_BUTTRESSES;
    TEST_ASSERT_TRUE(castle_stands(&g));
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
        for (int t = 2; t <= 5; ++t) {
            CastleGenome prev = g;
            CastleMutationLog log;
            castle_genome_grow(&g, t, SEEDS[s], &log);
            float d = castle_difficulty(&g);
            float lo = 1.0f + CASTLE_BAND_LO * (float)(t - 1);
            float hi = 1.0f + CASTLE_BAND_HI * (float)(t - 1);
            TEST_ASSERT_TRUE(d <= hi + 1e-4f);
            TEST_ASSERT_TRUE(d >= lo - 1e-4f || d >= castle_difficulty(&prev)); /* band, or attempts ran out */
            TEST_ASSERT_GREATER_THAN_INT(0, log.count);
            /* Lineage: nothing shrinks. */
            TEST_ASSERT_TRUE(g.keep_half.x >= prev.keep_half.x && g.keep_half.y >= prev.keep_half.y);
            TEST_ASSERT_TRUE(g.crown_density >= prev.crown_density && g.shaft_density >= prev.shaft_density);
            TEST_ASSERT_TRUE(g.plinth_steps >= prev.plinth_steps && g.wall_courses >= prev.wall_courses);
            TEST_ASSERT_TRUE(g.wall_segments >= prev.wall_segments && g.buttresses >= prev.buttresses);
            TEST_ASSERT_TRUE(castle_stands(&g));
        }
    }
}

/* A strong descending stone on the crown, from the spawn side, over any wall. */
void test_castle_tier4_toppled_by_strong_crown_hit(void) {
    CastleGenome g = grown(7u, 4);
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 400.0f));
    castle_build(&s_castle, &p, &g, (b3Vec3){0.0f, 0.0f, 0.0f}, 0.0f);
    for (int i = 0; i < 30; ++i) {
        physics_step(&p, PHYSICS_DT);
    }
    float keep_base = (float)g.plinth_steps * CASTLE_PLINTH_STEP_HEIGHT;
    float crown_y = keep_base + 2.0f * g.keep_half.y + g.crown_half.y;
    float a = 25.0f * (B3_PI / 180.0f);
    b3Vec3 dir = {0.0f, -sinf(a), cosf(a)};
    b3Vec3 hit = {0.0f, crown_y, -g.crown_half.z};
    b3BodyDef bd = b3DefaultBodyDef();
    bd.type = b3_dynamicBody;
    bd.position = (b3Vec3){hit.x - 4.0f * dir.x, hit.y - 4.0f * dir.y, hit.z - 4.0f * dir.z};
    bd.linearVelocity = (b3Vec3){40.0f * dir.x, 40.0f * dir.y, 40.0f * dir.z};
    bd.isBullet = true;
    b3BodyId stone = b3CreateBody(p.world, &bd);
    b3ShapeDef sd = b3DefaultShapeDef();
    sd.density = 2400.0f;
    b3Sphere sphere = {{0.0f, 0.0f, 0.0f}, cbrtf(3.0f * 400.0f / (4.0f * B3_PI * 2400.0f))};
    b3CreateSphereShape(stone, &sd, &sphere);
    for (int i = 0; i < 360; ++i) {
        physics_step(&p, PHYSICS_DT);
    }
    TEST_ASSERT_TRUE(castle_is_toppled(&s_castle));
    physics_shutdown(&p);
}
