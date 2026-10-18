#include "world/placement.h"
#include "unity.h"

#include <math.h>

/* Returns the first seed in [1,16] whose island admits a placement, or 0. */
static uint32_t find_placeable(Island *is, Placement *pl) {
    for (uint32_t seed = 1u; seed <= 16u; ++seed) {
        IslandParams ip = island_default_params(seed);
        if (!island_generate(is, &ip)) {
            continue;
        }
        if (placement_choose(is, seed, PLACEMENT_DEFAULT_PAD, pl)) {
            return seed;
        }
        island_free(is);
    }
    return 0u;
}

void test_placement_finds_a_valid_layout(void) {
    Island is;
    Placement pl;
    uint32_t seed = find_placeable(&is, &pl);
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, seed);

    TEST_ASSERT_TRUE(island_is_land(&is, pl.castle_base.x, pl.castle_base.z));
    TEST_ASSERT_TRUE(island_is_land(&is, pl.treb_pos.x, pl.treb_pos.z));
    float dx = pl.castle_base.x - pl.treb_pos.x;
    float dz = pl.castle_base.z - pl.treb_pos.z;
    float d = sqrtf(dx * dx + dz * dz);
    TEST_ASSERT_TRUE(d >= PLACEMENT_MIN_DIST && d <= PLACEMENT_MAX_DIST);

    /* yaw faces the castle: forward = (sin yaw, 0, cos yaw) */
    float fx = sinf(pl.treb_yaw);
    float fz = cosf(pl.treb_yaw);
    TEST_ASSERT_GREATER_THAN_FLOAT(0.99f, (fx * dx + fz * dz) / d);

    /* pad is flat and the castle sits on it */
    for (int k = 0; k < 4; ++k) {
        float ox = (k & 1) ? 5.0f : -5.0f;
        float oz = (k & 2) ? 5.0f : -5.0f;
        TEST_ASSERT_FLOAT_WITHIN(0.01f, pl.castle_base.y,
                                 island_height_at(&is, pl.castle_base.x + ox, pl.castle_base.z + oz));
    }
    TEST_ASSERT_FLOAT_WITHIN(0.01f, island_height_at(&is, pl.treb_pos.x, pl.treb_pos.z) + PLACEMENT_SPAWN_CLEARANCE,
                             pl.treb_pos.y);
    island_free(&is);
}

void test_placement_is_deterministic(void) {
    Island a;
    Island b;
    Placement pa;
    Placement pb;
    uint32_t sa = find_placeable(&a, &pa);
    uint32_t sb = find_placeable(&b, &pb);
    TEST_ASSERT_EQUAL_UINT32(sa, sb);
    TEST_ASSERT_EQUAL_MEMORY(&pa, &pb, sizeof pa);
    island_free(&a);
    island_free(&b);
}
