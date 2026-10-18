#include "world/castle.h"
#include "world/island.h"
#include "world/placement.h"
#include "world/trebuchet.h"
#include "unity.h"

#include <math.h>

void test_integration_trebuchet_and_castle_hold_still_on_island(void) {
    Island is = {0};
    Placement pl;
    uint32_t seed = 0u;
    for (uint32_t s = 1u; s <= 16u; ++s) {
        IslandParams ip = island_default_params(s);
        if (!island_generate(&is, &ip)) {
            continue;
        }
        if (placement_choose(&is, s, PLACEMENT_DEFAULT_PAD, &pl)) {
            seed = s;
            break;
        }
        island_free(&is);
    }
    TEST_ASSERT_NOT_EQUAL_UINT32(0u, seed);

    Physics p;
    physics_init(&p);
    TerrainDesc td = island_terrain_desc(&is);
    TEST_ASSERT_TRUE(physics_create_terrain(&p, &td));
    Castle castle;
    Trebuchet t;
    TrebuchetSpec spec = trebuchet_default_spec();
    CastleGenome g = castle_genome_base();
    castle_build(&castle, &p, &g, pl.castle_base, pl.treb_yaw);
    trebuchet_build(&t, &p, &spec, pl.treb_pos, pl.treb_yaw, is.sea_level - 1.0f);

    TrebuchetInput in = {.brace = true};
    int n = (int)(3.0f / PHYSICS_DT + 0.5f);
    for (int i = 0; i < n; ++i) {
        trebuchet_apply_input(&t, &in, PHYSICS_DT);
        physics_step(&p, PHYSICS_DT);
        trebuchet_update(&t, PHYSICS_DT);
    }

    b3Vec3 pos = b3Body_GetPosition(t.chassis);
    float dx = pos.x - pl.treb_pos.x;
    float dz = pos.z - pl.treb_pos.z;
    b3Vec3 up = b3RotateVector(b3Body_GetRotation(t.chassis), b3Vec3_axisY);
    TEST_ASSERT_FALSE(trebuchet_is_sunk(&t));
    TEST_ASSERT_FALSE(castle_is_toppled(&castle));
    TEST_ASSERT_LESS_THAN_FLOAT(2.0f, sqrtf(dx * dx + dz * dz));
    TEST_ASSERT_GREATER_THAN_FLOAT(0.9f, up.y);

    physics_shutdown(&p);
    island_free(&is);
}
