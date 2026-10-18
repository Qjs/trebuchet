#include "world/scatter.h"
#include "world/island.h"
#include "world/placement.h"
#include "physics/physics.h"
#include "unity.h"
#include "world/run_tuning.h"
#include "world/trebuchet.h"

#include <math.h>
#include <string.h>

static Scatter s1, s2; /* large; off the stack */

static float hdist(b3Vec3 a, b3Vec3 b) {
    return sqrtf((a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z));
}

static bool make_island(uint32_t seed, Island *is, Placement *pl) {
    IslandParams ip = island_default_params(seed);
    if (!island_generate(is, &ip)) {
        return false;
    }
    if (!placement_choose(is, seed, PLACEMENT_DEFAULT_PAD, pl)) {
        island_free(is);
        return false;
    }
    return true;
}

void test_scatter_is_deterministic(void) {
    Island is;
    Placement pl;
    TEST_ASSERT_TRUE(make_island(7u, &is, &pl));
    TEST_ASSERT_TRUE(scatter_generate(&is, &pl, 7u, &s1));
    TEST_ASSERT_TRUE(scatter_generate(&is, &pl, 7u, &s2));
    TEST_ASSERT_EQUAL_MEMORY(&s1, &s2, sizeof s1);
    island_free(&is);
}

void test_scatter_stones_respect_rules(void) {
    Island is;
    Placement pl;
    TEST_ASSERT_TRUE(make_island(7u, &is, &pl));
    TEST_ASSERT_TRUE(scatter_generate(&is, &pl, 7u, &s1));
    TEST_ASSERT_GREATER_OR_EQUAL_INT(SCATTER_MIN_STONES, s1.stone_count);
    for (int i = 0; i < s1.stone_count; ++i) {
        const ScatterStone *st = &s1.stones[i];
        TEST_ASSERT_TRUE(st->mass >= 60.0f && st->mass <= 400.0f);
        TEST_ASSERT_GREATER_THAN_FLOAT(is.sea_level + 1.0f, st->pos.y);
        TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(15.0f, hdist(st->pos, pl.treb_pos));
        TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(15.0f, hdist(st->pos, pl.castle_base));
        for (int j = 0; j < i; ++j) {
            TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(12.0f, hdist(st->pos, s1.stones[j].pos));
        }
    }
    TEST_ASSERT_GREATER_THAN_INT(0, s1.tree_count);
    for (int i = 0; i < s1.tree_count; ++i) {
        TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(14.0f, hdist(s1.trees[i].pos, pl.castle_base));
        TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(10.0f, hdist(s1.trees[i].pos, pl.treb_pos));
    }
    island_free(&is);
}

void test_scatter_nearest_stone_and_remove(void) {
    memset(&s1, 0, sizeof s1);
    s1.stones[0] = (ScatterStone){{10.0f, 0.0f, 0.0f}, 100.0f};
    s1.stones[1] = (ScatterStone){{4.0f, 50.0f, 0.0f}, 200.0f}; /* height ignored: horizontal distance 4 */
    s1.stones[2] = (ScatterStone){{0.0f, 0.0f, 5.0f}, 300.0f};
    s1.stone_count = 3;
    b3Vec3 o = {0.0f, 0.0f, 0.0f};
    TEST_ASSERT_EQUAL_INT(1, scatter_nearest_stone(&s1, o, 6.0f));
    TEST_ASSERT_EQUAL_INT(-1, scatter_nearest_stone(&s1, o, 3.0f));
    scatter_remove_stone(&s1, 1);
    TEST_ASSERT_EQUAL_INT(2, s1.stone_count);
    TEST_ASSERT_EQUAL_INT(1, scatter_nearest_stone(&s1, o, 6.0f)); /* stone 2 swapped into slot 1 */
    TEST_ASSERT_EQUAL_FLOAT(300.0f, s1.stones[1].mass);
}

void test_scatter_tree_trunk_blocks_trebuchet(void) {
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 200.0f));
    memset(&s1, 0, sizeof s1);
    s1.trees[0] = (ScatterTree){{0.0f, 0.0f, 12.0f}, 1.0f};
    s1.tree_count = 1;
    scatter_create_tree_bodies(&s1, &p);
    TrebuchetSpec spec = trebuchet_default_spec();
    Trebuchet t;
    trebuchet_build(&t, &p, &spec, (b3Vec3){0.0f, 1.3f, 0.0f}, 0.0f, -20.0f);
    TrebuchetInput drive = {.throttle = 1.0f};
    for (int i = 0; i < 6 * 60; ++i) {
        trebuchet_apply_input(&t, &drive, PHYSICS_DT);
        physics_step(&p, PHYSICS_DT);
        trebuchet_update(&t, PHYSICS_DT);
    }
    /* Chassis half length 2.5 m: its center must stay short of the trunk. */
    TEST_ASSERT_GREATER_THAN_FLOAT(6.0f, b3Body_GetPosition(t.chassis).z);
    TEST_ASSERT_LESS_THAN_FLOAT(12.0f - TREE_TRUNK_RADIUS, b3Body_GetPosition(t.chassis).z);
    physics_shutdown(&p);
}

static float seg_hdist(b3Vec3 p, b3Vec3 a, b3Vec3 b) {
    float dx = b.x - a.x;
    float dz = b.z - a.z;
    float t = ((p.x - a.x) * dx + (p.z - a.z) * dz) / (dx * dx + dz * dz);
    t = t < 0.0f ? 0.0f : (t > 1.0f ? 1.0f : t);
    return hdist(p, (b3Vec3){a.x + t * dx, 0.0f, a.z + t * dz});
}

void test_scatter_caches_respect_rules(void) {
    Island is;
    Placement pl;
    TEST_ASSERT_TRUE(make_island(7u, &is, &pl));
    TEST_ASSERT_TRUE(scatter_generate(&is, &pl, 7u, &s1));
    TEST_ASSERT_GREATER_THAN_INT(0, s1.cache_count);
    TEST_ASSERT_LESS_OR_EQUAL_INT(RUN_CACHE_COUNT, s1.cache_count);
    for (int i = 0; i < s1.cache_count; ++i) {
        b3Vec3 c = s1.caches[i].pos;
        TEST_ASSERT_GREATER_THAN_FLOAT(is.sea_level + 1.0f, c.y);
        TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(RUN_CACHE_ROUTE_CLEARANCE, seg_hdist(c, pl.treb_pos, pl.castle_base));
        for (int j = 0; j < s1.stone_count; ++j) {
            TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(6.0f, hdist(c, s1.stones[j].pos));
        }
        for (int j = 0; j < i; ++j) {
            TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(6.0f, hdist(c, s1.caches[j].pos));
        }
    }
    island_free(&is);
}

/* Stone and tree layouts for seed 7, recorded before caches existed: caches must not disturb them. */
void test_scatter_caches_leave_stones_unchanged(void) {
    Island is;
    Placement pl;
    TEST_ASSERT_TRUE(make_island(7u, &is, &pl));
    TEST_ASSERT_TRUE(scatter_generate(&is, &pl, 7u, &s1));
    double sx = 0.0;
    double sz = 0.0;
    double tx = 0.0;
    for (int i = 0; i < s1.stone_count; ++i) {
        sx += s1.stones[i].pos.x;
        sz += s1.stones[i].pos.z + s1.stones[i].mass;
    }
    for (int i = 0; i < s1.tree_count; ++i) {
        tx += s1.trees[i].pos.x + s1.trees[i].pos.z + s1.trees[i].scale;
    }
    TEST_ASSERT_EQUAL_INT(14, s1.stone_count);
    TEST_ASSERT_EQUAL_INT(80, s1.tree_count);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 713.470f, (float)sx);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 2964.832f, (float)sz);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 5611.530f, (float)tx);
    island_free(&is);
}

void test_scatter_nearest_cache_and_remove(void) {
    memset(&s1, 0, sizeof s1);
    s1.caches[0] = (ScatterCache){{10.0f, 0.0f, 0.0f}};
    s1.caches[1] = (ScatterCache){{0.0f, 0.0f, 4.0f}};
    s1.cache_count = 2;
    b3Vec3 o = {0.0f, 0.0f, 0.0f};
    TEST_ASSERT_EQUAL_INT(1, scatter_nearest_cache(&s1, o, 6.0f));
    TEST_ASSERT_EQUAL_INT(-1, scatter_nearest_cache(&s1, o, 3.0f));
    scatter_remove_cache(&s1, 1);
    TEST_ASSERT_EQUAL_INT(1, s1.cache_count);
    TEST_ASSERT_EQUAL_INT(-1, scatter_nearest_cache(&s1, o, 6.0f));
}
