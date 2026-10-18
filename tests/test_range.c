#include "world/range.h"
#include "world/trebuchet.h"
#include "unity.h"

#include <math.h>

static ShotLog s_log; /* large; off the stack */

void test_range_field_is_flat_land(void) {
    Island f;
    TEST_ASSERT_TRUE(range_make_field(&f));
    float inner = 0.5f * RANGE_FIELD_SIZE - RANGE_FIELD_RIM - f.spacing; /* a cell in from the rim slope */
    for (float z = -inner; z <= inner; z += 37.0f) {
        for (float x = -inner; x <= inner; x += 41.0f) {
            TEST_ASSERT_FLOAT_WITHIN(1e-3f, RANGE_FIELD_HEIGHT, island_height_at(&f, x, z));
        }
    }
    TEST_ASSERT_FALSE(island_is_land(&f, 0.5f * RANGE_FIELD_SIZE - 1.0f, 0.0f)); /* sea at the edge */
    island_free(&f);
}

void test_range_markers_every_step_down_range(void) {
    Island f;
    TEST_ASSERT_TRUE(range_make_field(&f));
    RangeLayout l = range_layout(&f);
    for (int k = 0; k < RANGE_MARKER_COUNT; ++k) {
        b3Vec3 m = l.markers[k];
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, RANGE_MARKER_STEP * (float)(k + 1), hypotf(m.x - l.treb_pos.x, m.z - l.treb_pos.z));
        TEST_ASSERT_FLOAT_WITHIN(1e-3f, RANGE_FIELD_HEIGHT, m.y);
    }
    island_free(&f);
}

void test_range_distance_uses_first_impact(void) {
    shot_log_begin(&s_log, 1.0f, 10.0f, 0.1f);
    TEST_ASSERT_FLOAT_WITHIN(1e-6f, -1.0f, range_shot_distance(&s_log, (b3Vec3){0, 0, 0}));
    s_log.count = 3;
    s_log.samples[0].pos = (b3Vec3){0.0f, 5.0f, 10.0f};
    s_log.samples[1].pos = (b3Vec3){0.0f, 0.0f, 120.0f};
    s_log.samples[2].pos = (b3Vec3){0.0f, 0.0f, 140.0f}; /* rolled on */
    s_log.impact = 1;
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 120.0f, range_shot_distance(&s_log, (b3Vec3){0.0f, 0.0f, 0.0f}));
    s_log.impact = -1; /* splashed down unhit: its last sample */
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 140.0f, range_shot_distance(&s_log, (b3Vec3){0.0f, 0.0f, 0.0f}));
}

/* A real full-power shot on the range field lands past the first marker and measures where it hit. */
void test_range_real_shot_reaches_first_marker(void) {
    Island f;
    TEST_ASSERT_TRUE(range_make_field(&f));
    RangeLayout l = range_layout(&f);
    Physics p;
    physics_init(&p);
    TerrainDesc td = island_terrain_desc(&f);
    TEST_ASSERT_TRUE(physics_create_terrain(&p, &td));
    TrebuchetSpec spec = trebuchet_default_spec();
    static Trebuchet t;
    trebuchet_build(&t, &p, &spec, l.treb_pos, l.treb_yaw, f.sea_level - 1.0f);
    TrebuchetInput brace = {.brace = true};
    for (int i = 0; i < 90; ++i) {
        trebuchet_apply_input(&t, &brace, PHYSICS_DT);
        physics_step(&p, PHYSICS_DT);
        trebuchet_update(&t, PHYSICS_DT);
    }
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t, RANGE_MASS_DEFAULT));
    TEST_ASSERT_TRUE(trebuchet_fire(&t, 1.0f));
    b3Vec3 start = b3Body_GetPosition(t.chassis);
    for (int i = 0; i < 600; ++i) {
        trebuchet_apply_input(&t, &brace, PHYSICS_DT);
        physics_step(&p, PHYSICS_DT);
        trebuchet_update(&t, PHYSICS_DT);
        if (t.just_released) {
            shot_log_begin(&s_log, t.stone_mass, 9.81f, PHYSICS_DT);
        }
        if (t.stone_in_flight) {
            shot_log_record(&s_log, b3Body_GetPosition(t.stone), b3Body_GetLinearVelocity(t.stone));
        }
    }
    TEST_ASSERT_GREATER_OR_EQUAL_INT(0, s_log.impact);
    float d = range_shot_distance(&s_log, start);
    TEST_ASSERT_GREATER_THAN_FLOAT(RANGE_MARKER_STEP, d);
    b3Vec3 hit = s_log.samples[s_log.impact].pos;
    TEST_ASSERT_FLOAT_WITHIN(1.0f, RANGE_FIELD_HEIGHT, hit.y); /* it measured the landing on the field */
    physics_shutdown(&p);
    island_free(&f);
}
