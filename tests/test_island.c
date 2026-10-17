#include "world/island.h"
#include "unity.h"

#include <string.h>

void test_island_same_seed_is_identical(void) {
    IslandParams ip = island_default_params(7u);
    Island a;
    Island b;
    TEST_ASSERT_TRUE(island_generate(&a, &ip));
    TEST_ASSERT_TRUE(island_generate(&b, &ip));
    size_t bytes = sizeof(float) * (size_t)(ip.grid_n * ip.grid_n);
    TEST_ASSERT_EQUAL_MEMORY(a.heights, b.heights, bytes);
    island_free(&a);
    island_free(&b);
}

void test_island_different_seeds_differ(void) {
    IslandParams pa = island_default_params(7u);
    IslandParams pb = island_default_params(8u);
    Island a;
    Island b;
    TEST_ASSERT_TRUE(island_generate(&a, &pa));
    TEST_ASSERT_TRUE(island_generate(&b, &pb));
    size_t bytes = sizeof(float) * (size_t)(pa.grid_n * pa.grid_n);
    TEST_ASSERT_TRUE(memcmp(a.heights, b.heights, bytes) != 0);
    island_free(&a);
    island_free(&b);
}

void test_island_heights_in_range_with_land_and_sea(void) {
    IslandParams ip = island_default_params(7u);
    Island is;
    TEST_ASSERT_TRUE(island_generate(&is, &ip));
    float lo = 1e9f;
    float hi = -1e9f;
    for (int i = 0; i < ip.grid_n * ip.grid_n; ++i) {
        lo = is.heights[i] < lo ? is.heights[i] : lo;
        hi = is.heights[i] > hi ? is.heights[i] : hi;
    }
    TEST_ASSERT_GREATER_OR_EQUAL_FLOAT(-2.0f, lo);
    TEST_ASSERT_LESS_OR_EQUAL_FLOAT(ip.height_m, hi);
    TEST_ASSERT_GREATER_THAN_FLOAT(5.0f, hi);
    /* corners are open sea */
    TEST_ASSERT_LESS_THAN_FLOAT(is.sea_level, island_grid_height(&is, 0, 0));
    TEST_ASSERT_LESS_THAN_FLOAT(is.sea_level, island_grid_height(&is, ip.grid_n - 1, ip.grid_n - 1));
    island_free(&is);
}

void test_island_height_at_matches_grid_points(void) {
    IslandParams ip = island_default_params(7u);
    Island is;
    TEST_ASSERT_TRUE(island_generate(&is, &ip));
    for (int iz = 0; iz < ip.grid_n; iz += 16) {
        for (int ix = 0; ix < ip.grid_n; ix += 16) {
            b3Vec3 g = island_grid_pos(&is, ix, iz);
            TEST_ASSERT_FLOAT_WITHIN(1e-3f, g.y, island_height_at(&is, g.x, g.z));
        }
    }
    b3Vec3 last = island_grid_pos(&is, ip.grid_n - 1, ip.grid_n - 1);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.5f * ip.size_m, last.x);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 0.5f * ip.size_m, last.z);
    island_free(&is);
}

void test_island_flatten_pad_levels_center(void) {
    IslandParams ip = island_default_params(7u);
    Island is;
    TEST_ASSERT_TRUE(island_generate(&is, &ip));
    island_flatten_pad(&is, 0.0f, 0.0f, 10.0f, 12.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 12.0f, island_height_at(&is, 0.0f, 0.0f));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 12.0f, island_height_at(&is, 6.0f, -6.0f));
    island_free(&is);
}

void test_island_terrain_desc_matches_grid(void) {
    IslandParams ip = island_default_params(7u);
    Island is;
    TEST_ASSERT_TRUE(island_generate(&is, &ip));
    TerrainDesc d = island_terrain_desc(&is);
    TEST_ASSERT_EQUAL_PTR(is.heights, d.heights);
    TEST_ASSERT_EQUAL_INT(ip.grid_n, d.count_x);
    TEST_ASSERT_EQUAL_INT(ip.grid_n, d.count_z);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, is.spacing, d.spacing);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, -0.5f * ip.size_m, d.origin.x);
    island_free(&is);
}

void test_island_map_uv_hits_texel_centers(void) {
    Island is = {0};
    is.params.grid_n = 5;
    is.spacing = 10.0f;
    is.origin_x = -20.0f;
    is.origin_z = -20.0f;
    float u = 0.0f;
    float v = 0.0f;
    island_map_uv(&is, -20.0f, -20.0f, &u, &v); /* grid point (0,0): center of texel 0 */
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.1f, u);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.1f, v);
    island_map_uv(&is, 0.0f, 20.0f, &u, &v); /* grid point (2,4) */
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.5f, u);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, 0.9f, v);
}
