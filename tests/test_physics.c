#include "physics/physics.h"
#include "unity.h"

#include <stdlib.h>

static void step_seconds(Physics *p, float seconds) {
    int n = (int)(seconds / PHYSICS_DT + 0.5f);
    for (int i = 0; i < n; ++i) {
        physics_step(p, PHYSICS_DT);
    }
}

void test_physics_box_rests_on_flat_ground(void) {
    Physics p;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(&p, 100.0f));
    b3BodyId box = physics_create_box(&p, (b3Vec3){0.0f, 3.0f, 0.0f}, b3Quat_identity,
                                      (b3Vec3){1.0f, 1.0f, 1.0f}, 100.0f, 0.8f, true);
    step_seconds(&p, 3.0f);
    b3Vec3 pos = b3Body_GetPosition(box);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 1.0f, pos.y);
    physics_shutdown(&p);
}

void test_physics_terrain_columns_follow_x(void) {
    const int n = 33;
    const float spacing = 2.0f;
    float *h = malloc(sizeof(float) * (size_t)(n * n));
    TEST_ASSERT_NOT_NULL(h);
    for (int z = 0; z < n; ++z) {
        for (int x = 0; x < n; ++x) {
            h[z * n + x] = 0.5f * (float)x; /* rises along +x only */
        }
    }
    Physics p;
    physics_init(&p);
    TerrainDesc d = {.heights = h, .count_x = n, .count_z = n, .spacing = spacing,
                     .origin = {-32.0f, 0.0f, -32.0f}, .min_height = -1.0f, .max_height = 20.0f};
    TEST_ASSERT_TRUE(physics_create_terrain(&p, &d));
    free(h); /* the height field copies the heights */

    /* World x = 8 is grid column 20, so the ground height is 10 m. */
    b3BodyId box = physics_create_box(&p, (b3Vec3){8.0f, 13.0f, 0.0f}, b3Quat_identity,
                                      (b3Vec3){0.5f, 0.5f, 0.5f}, 100.0f, 0.9f, true);
    step_seconds(&p, 3.0f);
    b3Vec3 pos = b3Body_GetPosition(box);
    TEST_ASSERT_FLOAT_WITHIN(0.4f, 10.5f, pos.y);
    physics_shutdown(&p);
}
