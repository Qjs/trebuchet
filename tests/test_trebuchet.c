#include "world/run.h"
#include "world/shot_log.h"
#include "world/trebuchet.h"
#include "unity.h"

#include <math.h>

static void treb_setup(Physics *p, Trebuchet *t, float ground_size) {
    physics_init(p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(p, ground_size));
    TrebuchetSpec spec = trebuchet_default_spec();
    trebuchet_build(t, p, &spec, (b3Vec3){0.0f, 1.3f, 0.0f}, 0.0f, -20.0f);
}

static void treb_step(Physics *p, Trebuchet *t, const TrebuchetInput *in) {
    trebuchet_apply_input(t, in, PHYSICS_DT);
    physics_step(p, PHYSICS_DT);
    trebuchet_update(t, PHYSICS_DT);
}

static void treb_sim(Physics *p, Trebuchet *t, const TrebuchetInput *in, float seconds) {
    int n = (int)(seconds / PHYSICS_DT + 0.5f);
    for (int i = 0; i < n; ++i) {
        treb_step(p, t, in);
    }
}

void test_trebuchet_settles_on_flat_ground(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput idle = {0};
    treb_sim(&p, &t, &idle, 2.0f);
    b3Vec3 pos = b3Body_GetPosition(t.chassis);
    b3Vec3 vel = b3Body_GetLinearVelocity(t.chassis);
    b3Vec3 up = b3RotateVector(b3Body_GetRotation(t.chassis), b3Vec3_axisY);
    TEST_ASSERT_LESS_THAN_FLOAT(0.05f, b3Length(vel));
    TEST_ASSERT_GREATER_THAN_FLOAT(0.99f, up.y);
    TEST_ASSERT_GREATER_THAN_FLOAT(0.8f, pos.y);
    TEST_ASSERT_LESS_THAN_FLOAT(1.5f, pos.y);
    /* The suspension must carry the load, not rest on a travel limit. */
    const float margin = 0.02f;
    b3Transform cx = {pos, b3Body_GetRotation(t.chassis)};
    for (int i = 0; i < 4; ++i) {
        b3Vec3 local = b3InvTransformPoint(cx, b3Body_GetPosition(t.wheels[i]));
        TEST_ASSERT_GREATER_THAN_FLOAT(TREB_WHEEL_MOUNT_Y - TREB_SUSPENSION_TRAVEL + margin, local.y);
        TEST_ASSERT_LESS_THAN_FLOAT(TREB_WHEEL_MOUNT_Y + TREB_SUSPENSION_TRAVEL - margin, local.y);
    }
    physics_shutdown(&p);
}

void test_trebuchet_throttle_drives_forward(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput idle = {0};
    treb_sim(&p, &t, &idle, 1.0f);
    TrebuchetInput go = {.throttle = 1.0f};
    treb_sim(&p, &t, &go, 3.0f);
    TEST_ASSERT_GREATER_THAN_FLOAT(5.0f, b3Body_GetPosition(t.chassis).z);
    physics_shutdown(&p);
}

void test_trebuchet_reverse_drives_backward(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput idle = {0};
    treb_sim(&p, &t, &idle, 1.0f);
    TrebuchetInput back = {.throttle = -1.0f};
    treb_sim(&p, &t, &back, 3.0f);
    TEST_ASSERT_LESS_THAN_FLOAT(-2.0f, b3Body_GetPosition(t.chassis).z);
    physics_shutdown(&p);
}

void test_trebuchet_steer_left_turns_toward_positive_x(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput idle = {0};
    treb_sim(&p, &t, &idle, 1.0f);
    TrebuchetInput turn = {.throttle = 1.0f, .steer = 1.0f};
    treb_sim(&p, &t, &turn, 4.0f);
    TEST_ASSERT_GREATER_THAN_FLOAT(0.26f, trebuchet_yaw(&t)); /* > 15 degrees */
    physics_shutdown(&p);
}

void test_trebuchet_brace_holds_position(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput idle = {0};
    treb_sim(&p, &t, &idle, 1.0f);
    b3Vec3 before = b3Body_GetPosition(t.chassis);
    TrebuchetInput braced = {.throttle = 1.0f, .brace = true};
    treb_sim(&p, &t, &braced, 2.0f);
    b3Vec3 after = b3Body_GetPosition(t.chassis);
    TEST_ASSERT_LESS_THAN_FLOAT(0.1f, b3Distance(before, after));
    physics_shutdown(&p);
}

static float horiz_dist(b3Vec3 a, b3Vec3 b) {
    float dx = a.x - b.x;
    float dz = a.z - b.z;
    return sqrtf(dx * dx + dz * dz);
}

void test_trebuchet_arm_rests_at_cocked_angle(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    TEST_ASSERT_FLOAT_WITHIN(TREB_DEG(3.0f), TREB_ARM_REST, trebuchet_arm_angle(&t));
    TEST_ASSERT_EQUAL_INT(ARM_COCKED, t.arm_state);
    physics_shutdown(&p);
}

void test_trebuchet_loads_stone_of_requested_mass(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    TEST_ASSERT_FALSE(trebuchet_load_stone(&t, 0.0f));
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t, 250.0f));
    TEST_ASSERT_FLOAT_WITHIN(2.5f, 250.0f, b3Body_GetMass(t.stone));
    TEST_ASSERT_EQUAL_FLOAT(250.0f, t.stone_mass);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, trebuchet_stone_radius(&t.spec, 250.0f), t.stone_radius);
    TEST_ASSERT_FALSE(trebuchet_load_stone(&t, 100.0f)); /* already loaded */
    physics_shutdown(&p);
}

void test_trebuchet_unload_removes_stone(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    TEST_ASSERT_FALSE(trebuchet_unload_stone(&t)); /* nothing loaded */
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t, 150.0f));
    TEST_ASSERT_TRUE(trebuchet_unload_stone(&t));
    TEST_ASSERT_FALSE(t.stone_loaded);
    TEST_ASSERT_TRUE(B3_IS_NULL(t.stone));
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t, 300.0f)); /* can load again */
    physics_shutdown(&p);
}

/* Measured release speed vs. the energy-model preview over the mass / release angle / power grid. */
void test_trebuchet_preview_tracks_stone_mass(void) {
    static const float MASSES[] = {60.0f, 150.0f, 250.0f, 400.0f};
    static const float RELEASE_DEG[] = {30.0f, 45.0f, 60.0f};
    static const float POWERS[] = {0.6f, 1.0f};
    for (int mi = 0; mi < 4; ++mi) {
        for (int ri = 0; ri < 3; ++ri) {
            for (int pi = 0; pi < 2; ++pi) {
                Physics p;
                Trebuchet t;
                treb_setup(&p, &t, 400.0f);
                t.release_angle = TREB_DEG(RELEASE_DEG[ri]);
                TrebuchetInput brace = {.brace = true};
                treb_sim(&p, &t, &brace, 1.0f);
                TEST_ASSERT_TRUE(trebuchet_load_stone(&t, MASSES[mi]));
                treb_sim(&p, &t, &brace, 0.5f);
                float predicted = b3Length(trebuchet_predict_release_velocity(&t, POWERS[pi]));
                TEST_ASSERT_TRUE(trebuchet_fire(&t, POWERS[pi]));
                float measured = -1.0f;
                for (int i = 0; i < 300 && measured < 0.0f; ++i) {
                    treb_step(&p, &t, &brace);
                    if (t.just_released) {
                        measured = b3Length(t.release_velocity);
                    }
                }
                TEST_ASSERT_GREATER_THAN_FLOAT(0.0f, measured);
                TEST_ASSERT_FLOAT_WITHIN(0.10f * measured, measured, predicted);
                physics_shutdown(&p);
            }
        }
    }
}

void test_trebuchet_cannot_unload_while_swinging(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t, 157.0f));
    TEST_ASSERT_TRUE(trebuchet_fire(&t, 1.0f));
    treb_step(&p, &t, &brace);
    TEST_ASSERT_EQUAL_INT(ARM_SWINGING, t.arm_state);
    TEST_ASSERT_FALSE(trebuchet_unload_stone(&t));
    TEST_ASSERT_TRUE(t.stone_loaded);
    physics_shutdown(&p);
}

void test_trebuchet_fire_requires_loaded_stone(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TEST_ASSERT_FALSE(trebuchet_fire(&t, 1.0f));
    physics_shutdown(&p);
}

void test_trebuchet_full_power_throw_lands_far(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 600.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t, 157.0f));
    treb_sim(&p, &t, &brace, 0.5f);
    b3Vec3 start = b3Body_GetPosition(t.chassis);
    b3Vec3 predicted = trebuchet_predict_release_velocity(&t, 1.0f);
    TEST_ASSERT_TRUE(trebuchet_fire(&t, 1.0f));

    bool released = false;
    float landing = -1.0f;
    for (int i = 0; i < 600 && landing < 0.0f; ++i) {
        treb_step(&p, &t, &brace);
        if (t.just_released) {
            released = true;
            float lp = b3Length(predicted);
            TEST_ASSERT_FLOAT_WITHIN(0.2f * lp, lp, b3Length(t.release_velocity));
            TEST_ASSERT_GREATER_THAN_FLOAT(0.9f, b3Dot(b3Normalize(predicted), b3Normalize(t.release_velocity)));
        }
        if (t.stone_in_flight && b3Body_GetPosition(t.stone).y < 0.5f) {
            landing = horiz_dist(b3Body_GetPosition(t.stone), start);
        }
    }
    TEST_ASSERT_TRUE(released);
    TEST_ASSERT_GREATER_THAN_FLOAT(80.0f, landing);
    physics_shutdown(&p);
}

void test_trebuchet_braced_throw_keeps_chassis_still(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 600.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t, 157.0f));
    treb_sim(&p, &t, &brace, 0.5f);
    b3Vec3 before = b3Body_GetPosition(t.chassis);
    TEST_ASSERT_TRUE(trebuchet_fire(&t, 1.0f));
    treb_sim(&p, &t, &brace, 3.0f);
    TEST_ASSERT_LESS_THAN_FLOAT(0.5f, horiz_dist(before, b3Body_GetPosition(t.chassis)));
    b3Vec3 up = b3RotateVector(b3Body_GetRotation(t.chassis), b3Vec3_axisY);
    TEST_ASSERT_GREATER_THAN_FLOAT(0.98f, up.y);
    physics_shutdown(&p);
}

void test_trebuchet_stone_despawns_and_arm_recocks(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 600.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t, 157.0f));
    TEST_ASSERT_TRUE(trebuchet_fire(&t, 1.0f));
    treb_sim(&p, &t, &brace, 10.0f);
    TEST_ASSERT_FALSE(t.stone_in_flight);
    TEST_ASSERT_TRUE(B3_IS_NULL(t.stone));
    TEST_ASSERT_EQUAL_INT(ARM_COCKED, t.arm_state);
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t, 157.0f)); /* can load the next one */
    physics_shutdown(&p);
}

void test_trebuchet_yaw_nudge_rotates_braced_rig(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    float before = trebuchet_yaw(&t);
    TrebuchetInput nudge = {.brace = true, .aim_yaw_nudge = 1.0f};
    treb_sim(&p, &t, &nudge, 1.0f);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.4f, trebuchet_yaw(&t) - before);
    physics_shutdown(&p);
}

void test_trebuchet_predicted_velocity_matches_geometry(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    t.release_angle = TREB_DEG(45.0f);
    b3Vec3 v = trebuchet_predict_release_velocity(&t, 1.0f);
    float expected = t.spec.max_arm_speed * 0.75f * t.spec.arm_length;
    TEST_ASSERT_FLOAT_WITHIN(0.01f * expected, expected, b3Length(v));
    TEST_ASSERT_GREATER_THAN_FLOAT(0.0f, v.y);
    TEST_ASSERT_GREATER_THAN_FLOAT(0.0f, v.z); /* forward at yaw 0 */
    TEST_ASSERT_FLOAT_WITHIN(0.5f, v.y, v.z);   /* 45 degrees */
    physics_shutdown(&p);
}

static bool sunk_after_settle(float ground_y, float kill_y) {
    enum { N = 33 };
    float heights[N * N];
    for (int i = 0; i < N * N; ++i) {
        heights[i] = ground_y;
    }
    TerrainDesc d = {.heights = heights,
                     .count_x = N,
                     .count_z = N,
                     .spacing = 10.0f,
                     .origin = {-160.0f, 0.0f, -160.0f},
                     .min_height = -3.0f,
                     .max_height = 1.0f};
    Physics p;
    Trebuchet t;
    physics_init(&p);
    TEST_ASSERT_TRUE(physics_create_terrain(&p, &d));
    TrebuchetSpec spec = trebuchet_default_spec();
    trebuchet_build(&t, &p, &spec, (b3Vec3){0.0f, ground_y + 1.3f, 0.0f}, 0.0f, kill_y);
    TrebuchetInput idle = {0};
    treb_sim(&p, &t, &idle, 2.0f);
    bool sunk = trebuchet_is_sunk(&t);
    physics_shutdown(&p);
    return sunk;
}

void test_trebuchet_resting_on_seabed_is_sunk(void) {
    TEST_ASSERT_TRUE(sunk_after_settle(-2.0f, -1.0f));
}

void test_trebuchet_on_dry_ground_is_not_sunk(void) {
    TEST_ASSERT_FALSE(sunk_after_settle(0.0f, -1.0f));
}

/* World y of the bottom of foot pad i (parts leg_part + 4 + i). */
static float foot_bottom_y(const Trebuchet *t, int i) {
    const TrebPart *pad = &t->parts[t->leg_part + 4 + i];
    b3Vec3 c = b3TransformPoint(b3Body_GetTransform(t->chassis), pad->local.p);
    return c.y - pad->half.y;
}

void test_trebuchet_legs_deploy_and_stow(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput idle = {0};
    treb_sim(&p, &t, &idle, 1.0f);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, t.leg_deploy);
    TEST_ASSERT_GREATER_THAN_FLOAT(1.0f, foot_bottom_y(&t, 0)); /* stowed legs point up */

    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 0.5f * TREB_LEG_DEPLOY_SECONDS);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.5f, t.leg_deploy);
    TEST_ASSERT_FALSE(trebuchet_legs_planted(&t));
    treb_sim(&p, &t, &brace, 0.6f * TREB_LEG_DEPLOY_SECONDS);
    TEST_ASSERT_TRUE(trebuchet_legs_planted(&t));
    for (int i = 0; i < 4; ++i) {
        TEST_ASSERT_FLOAT_WITHIN(0.15f, 0.0f, foot_bottom_y(&t, i)); /* feet on the ground */
    }

    treb_sim(&p, &t, &idle, 0.5f * TREB_LEG_DEPLOY_SECONDS);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, 0.5f, t.leg_deploy);
    treb_sim(&p, &t, &idle, 0.6f * TREB_LEG_DEPLOY_SECONDS);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, t.leg_deploy);
    physics_shutdown(&p);
}

void test_trebuchet_fire_waits_for_planted_legs(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput idle = {0};
    treb_sim(&p, &t, &idle, 1.0f);
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t, 150.0f));
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 0.5f * TREB_LEG_DEPLOY_SECONDS);
    TEST_ASSERT_FALSE(trebuchet_fire(&t, 1.0f));
    TEST_ASSERT_EQUAL_INT(ARM_COCKED, t.arm_state);
    treb_sim(&p, &t, &brace, 0.6f * TREB_LEG_DEPLOY_SECONDS);
    TEST_ASSERT_TRUE(trebuchet_fire(&t, 1.0f));
    physics_shutdown(&p);
}

void test_trebuchet_throttle_ignored_until_legs_stowed(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 200.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    float z0 = b3Body_GetPosition(t.chassis).z;
    TrebuchetInput go = {.throttle = 1.0f};
    treb_sim(&p, &t, &go, 0.9f * TREB_LEG_DEPLOY_SECONDS);
    TEST_ASSERT_GREATER_THAN_FLOAT(0.0f, t.leg_deploy);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, z0, b3Body_GetPosition(t.chassis).z);
    treb_sim(&p, &t, &go, 3.0f);
    TEST_ASSERT_GREATER_THAN_FLOAT(z0 + 3.0f, b3Body_GetPosition(t.chassis).z);
    physics_shutdown(&p);
}

static ShotLog s_shot; /* large; keep it off the stack */

void test_trebuchet_shot_log_marks_ground_impact(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 600.0f);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t, 157.0f));
    treb_sim(&p, &t, &brace, 0.5f);
    TEST_ASSERT_TRUE(trebuchet_fire(&t, 1.0f));
    for (int i = 0; i < 900; ++i) {
        treb_step(&p, &t, &brace);
        if (t.just_released) {
            shot_log_begin(&s_shot, t.stone_mass, 9.81f, PHYSICS_DT);
        }
        if (t.stone_in_flight) {
            shot_log_record(&s_shot, b3Body_GetPosition(t.stone), b3Body_GetLinearVelocity(t.stone));
        }
    }
    TEST_ASSERT_GREATER_THAN_INT(30, s_shot.impact); /* not at release: well into the flight */
    const ShotSample *hit = &s_shot.samples[s_shot.impact];
    TEST_ASSERT_FLOAT_WITHIN(1.0f, 0.0f, hit->pos.y); /* on the flat ground */
    for (int i = 1; i < s_shot.impact; ++i) {
        TEST_ASSERT_GREATER_THAN_FLOAT(0.0f, s_shot.samples[i].pos.y);
    }
    physics_shutdown(&p);
}

static void treb_setup_spec(Physics *p, Trebuchet *t, const TrebuchetSpec *spec) {
    physics_init(p);
    TEST_ASSERT_TRUE(physics_create_flat_ground(p, 600.0f));
    trebuchet_build(t, p, spec, (b3Vec3){0.0f, 1.3f, 0.0f}, 0.0f, -20.0f);
}

void test_trebuchet_spec_wheel_track(void) {
    Physics p;
    Trebuchet t;
    TrebuchetSpec spec = trebuchet_default_spec();
    spec.wheel_x = 2.3f;
    treb_setup_spec(&p, &t, &spec);
    b3Vec3 local = b3InvTransformPoint(b3Body_GetTransform(t.chassis), b3Body_GetPosition(t.wheels[0]));
    TEST_ASSERT_FLOAT_WITHIN(0.01f, 2.3f, local.x);
    physics_shutdown(&p);
}

void test_trebuchet_spec_counterweight_mass(void) {
    Physics p;
    Trebuchet t;
    TrebuchetSpec spec = trebuchet_default_spec();
    treb_setup_spec(&p, &t, &spec);
    float base = b3Body_GetMass(t.arm);
    physics_shutdown(&p);
    spec.counterweight_half = 0.7f;
    treb_setup_spec(&p, &t, &spec);
    /* Arm density is 100 kg/m^3: the cube grows from 1.0 m to 1.4 m on a side. */
    TEST_ASSERT_FLOAT_WITHIN(2.0f, base + 100.0f * (1.4f * 1.4f * 1.4f - 1.0f), b3Body_GetMass(t.arm));
    physics_shutdown(&p);
}

void test_trebuchet_spec_extra_chassis_mass(void) {
    Physics p;
    Trebuchet t;
    TrebuchetSpec spec = trebuchet_default_spec();
    treb_setup_spec(&p, &t, &spec);
    float base = b3Body_GetMass(t.chassis);
    int parts = t.part_count;
    physics_shutdown(&p);
    spec.extra_chassis_mass = 300.0f;
    treb_setup_spec(&p, &t, &spec);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, base + 300.0f, b3Body_GetMass(t.chassis));
    TEST_ASSERT_EQUAL_INT(parts + 1, t.part_count); /* the rack is drawn */
    physics_shutdown(&p);
}

static float drive_distance(const TrebuchetSpec *spec, float seconds) {
    Physics p;
    Trebuchet t;
    treb_setup_spec(&p, &t, spec);
    TrebuchetInput idle = {0};
    treb_sim(&p, &t, &idle, 1.0f);
    float z0 = b3Body_GetPosition(t.chassis).z;
    TrebuchetInput go = {.throttle = 1.0f};
    treb_sim(&p, &t, &go, seconds);
    float d = b3Body_GetPosition(t.chassis).z - z0;
    physics_shutdown(&p);
    return d;
}

void test_trebuchet_spec_gearing_faster(void) {
    TrebuchetSpec spec = trebuchet_default_spec();
    float base = drive_distance(&spec, 6.0f);
    spec.max_wheel_speed *= 1.3f;
    spec.drive_torque *= 0.75f;
    TEST_ASSERT_GREATER_THAN_FLOAT(base * 1.1f, drive_distance(&spec, 6.0f));
}

void test_trebuchet_reset_pose_restores_rig(void) {
    Physics p;
    Trebuchet t;
    treb_setup(&p, &t, 600.0f);
    TrebuchetInput idle = {0};
    treb_sim(&p, &t, &idle, 1.0f);
    /* Drop the whole rig somewhere else and tumble it onto its side. */
    trebuchet_reset_pose(&t, (b3Vec3){30.0f, 4.0f, 10.0f}, 1.0f);
    b3Body_SetAngularVelocity(t.chassis, (b3Vec3){0.0f, 0.0f, 4.0f});
    treb_sim(&p, &t, &idle, 2.0f);
    TEST_ASSERT_GREATER_THAN_FLOAT(10.0f, hypotf(b3Body_GetPosition(t.chassis).x, b3Body_GetPosition(t.chassis).z));
    trebuchet_reset_pose(&t, (b3Vec3){0.0f, 1.3f, 0.0f}, 0.0f);
    treb_sim(&p, &t, &idle, 1.0f);
    b3Vec3 pos = b3Body_GetPosition(t.chassis);
    b3Vec3 up = b3RotateVector(b3Body_GetRotation(t.chassis), b3Vec3_axisY);
    TEST_ASSERT_LESS_THAN_FLOAT(0.3f, hypotf(pos.x, pos.z));
    TEST_ASSERT_GREATER_THAN_FLOAT(0.99f, up.y);
    TEST_ASSERT_EQUAL_INT(ARM_COCKED, t.arm_state);
    TEST_ASSERT_FLOAT_WITHIN(0.05f, TREB_ARM_REST, trebuchet_arm_angle(&t));
    physics_shutdown(&p);
}

/* Release speed with every upgrade at max level: the preview must stay within 10% of the measured throw. */
static float measured_release_speed(const TrebuchetSpec *spec, float mass, float *predicted) {
    Physics p;
    Trebuchet t;
    treb_setup_spec(&p, &t, spec);
    TrebuchetInput brace = {.brace = true};
    treb_sim(&p, &t, &brace, 1.0f);
    TEST_ASSERT_TRUE(trebuchet_load_stone(&t, mass));
    treb_sim(&p, &t, &brace, 0.5f);
    *predicted = b3Length(trebuchet_predict_release_velocity(&t, 1.0f));
    TEST_ASSERT_TRUE(trebuchet_fire(&t, 1.0f));
    float v = 0.0f;
    for (int i = 0; i < 300 && v == 0.0f; ++i) {
        treb_step(&p, &t, &brace);
        if (t.just_released) {
            v = b3Length(t.release_velocity);
        }
    }
    physics_shutdown(&p);
    return v;
}

void test_trebuchet_preview_with_all_upgrades(void) {
    TrebuchetSpec base = trebuchet_default_spec();
    Run maxed;
    run_start(&maxed, 1u, RUN_CAMPAIGN);
    for (int i = 0; i < UPG_COUNT; ++i) {
        maxed.level[i] = UPGRADES[i].max_level;
    }
    TrebuchetSpec spec = run_spec(&base, &maxed);
    const float masses[2] = {157.0f, 400.0f};
    for (int i = 0; i < 2; ++i) {
        float predicted = 0.0f;
        float v = measured_release_speed(&spec, masses[i], &predicted);
        TEST_ASSERT_GREATER_THAN_FLOAT(0.0f, v);
        TEST_ASSERT_FLOAT_WITHIN(0.10f * v, v, predicted);
    }
}
