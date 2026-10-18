#include "world/run.h"
#include "unity.h"

static uint32_t bit(UpgradeId id) {
    return 1u << (unsigned)id;
}

void test_run_start_resets(void) {
    Run r = {.island = 4, .scrap = 99, .score = 1234, .owned = 7u, .this_visit = 1u};
    run_start(&r);
    TEST_ASSERT_EQUAL_INT(1, r.island);
    TEST_ASSERT_EQUAL_INT(0, r.scrap);
    TEST_ASSERT_EQUAL_INT(0, r.score);
    TEST_ASSERT_EQUAL_UINT32(0u, r.owned);
    TEST_ASSERT_EQUAL_INT(0, run_mass_used(&r));
}

void test_run_buy_rules(void) {
    Run r;
    run_start(&r);
    r.scrap = UPGRADES[UPG_RACK].cost + 5;
    TEST_ASSERT_EQUAL_INT(RUN_BUY_SCRAP, run_buy_block(&r, UPG_COUNTERWEIGHT));
    TEST_ASSERT_TRUE(run_buy(&r, UPG_RACK));
    TEST_ASSERT_EQUAL_INT(5, r.scrap);
    TEST_ASSERT_TRUE(run_owns(&r, UPG_RACK));
    TEST_ASSERT_EQUAL_INT(UPGRADES[UPG_RACK].mass, run_mass_used(&r));
    r.scrap = 1000;
    TEST_ASSERT_EQUAL_INT(RUN_BUY_OWNED, run_buy_block(&r, UPG_RACK));
    TEST_ASSERT_FALSE(run_buy(&r, UPG_RACK));
    TEST_ASSERT_EQUAL_INT(1000, r.scrap);
}

void test_run_buy_respects_mass_capacity(void) {
    Run r;
    run_start(&r);
    r.scrap = 1000;
    TEST_ASSERT_TRUE(run_buy(&r, UPG_COUNTERWEIGHT)); /* 5 */
    TEST_ASSERT_TRUE(run_buy(&r, UPG_RACK));          /* 8 */
    TEST_ASSERT_EQUAL_INT(RUN_CHASSIS_CAPACITY, run_mass_used(&r));
    TEST_ASSERT_EQUAL_INT(RUN_BUY_MASS, run_buy_block(&r, UPG_ARM));
    TEST_ASSERT_TRUE(run_buy(&r, UPG_LENS)); /* massless still fits */
}

void test_run_refund_only_this_visit(void) {
    Run r;
    run_start(&r);
    r.scrap = 200;
    TEST_ASSERT_TRUE(run_buy(&r, UPG_LENS));
    run_begin_visit(&r);
    TEST_ASSERT_FALSE(run_refund(&r, UPG_LENS)); /* bought last visit: permanent */
    TEST_ASSERT_TRUE(run_buy(&r, UPG_ARM));
    int before = r.scrap;
    TEST_ASSERT_TRUE(run_refund(&r, UPG_ARM));
    TEST_ASSERT_EQUAL_INT(before + UPGRADES[UPG_ARM].cost, r.scrap);
    TEST_ASSERT_FALSE(run_owns(&r, UPG_ARM));
    TEST_ASSERT_FALSE(run_refund(&r, UPG_ARM));
    TEST_ASSERT_TRUE(run_owns(&r, UPG_LENS));
}

void test_run_award_minimal_win(void) {
    Run r;
    run_start(&r);
    IslandStats st = {.shots_fired = 4, .topple_shot_range = 90.0f, .seconds = RUN_PAR_SECONDS + 1.0f};
    RewardLine lines[REWARD_COUNT];
    int n = run_award(&r, &st, lines);
    TEST_ASSERT_EQUAL_INT(1, n);
    TEST_ASSERT_EQUAL_INT(REWARD_CLEARED, lines[0].id);
    TEST_ASSERT_EQUAL_INT(REWARDS[REWARD_CLEARED].scrap, r.scrap);
    TEST_ASSERT_EQUAL_INT(REWARDS[REWARD_CLEARED].score, r.score);
}

void test_run_award_all_bonuses(void) {
    Run r;
    run_start(&r);
    IslandStats st = {.shots_fired = 1,
                      .toppled_by_first = true,
                      .topple_shot_range = RUN_LONG_SHOT_METERS + 10.0f,
                      .seconds = RUN_PAR_SECONDS - 80.5f,
                      .stones_in_cargo = 2,
                      .caches_found = 3};
    RewardLine lines[REWARD_COUNT];
    int n = run_award(&r, &st, lines);
    TEST_ASSERT_EQUAL_INT(REWARD_COUNT, n);
    int scrap = 0;
    int score = 0;
    for (int i = 0; i < n; ++i) {
        TEST_ASSERT_EQUAL_INT(i, lines[i].id); /* in table order */
        scrap += lines[i].scrap;
        score += lines[i].score;
    }
    TEST_ASSERT_EQUAL_INT(REWARDS[REWARD_FAST].score * 80, lines[REWARD_FAST].score);
    TEST_ASSERT_EQUAL_INT(2, lines[REWARD_STONE].count);
    TEST_ASSERT_EQUAL_INT(REWARDS[REWARD_STONE].scrap * 2, lines[REWARD_STONE].scrap);
    TEST_ASSERT_EQUAL_INT(REWARDS[REWARD_CACHE].scrap * 3, lines[REWARD_CACHE].scrap);
    TEST_ASSERT_EQUAL_INT(scrap, r.scrap);
    TEST_ASSERT_EQUAL_INT(score, r.score);
}

void test_run_spec_identity_and_each_upgrade(void) {
    TrebuchetSpec base = trebuchet_default_spec();
    TrebuchetSpec none = run_spec(&base, 0u);
    TEST_ASSERT_EQUAL_MEMORY(&base, &none, sizeof base);

    TrebuchetSpec s = run_spec(&base, bit(UPG_COUNTERWEIGHT));
    TEST_ASSERT_EQUAL_FLOAT(base.motor_torque * RUN_CW_TORQUE_SCALE, s.motor_torque);
    TEST_ASSERT_EQUAL_FLOAT(RUN_CW_HALF, s.counterweight_half);
    s = run_spec(&base, bit(UPG_ARM));
    TEST_ASSERT_EQUAL_FLOAT(RUN_ARM_LENGTH, s.arm_length);
    s = run_spec(&base, bit(UPG_GEARING));
    TEST_ASSERT_EQUAL_FLOAT(base.max_wheel_speed * RUN_GEAR_SPEED_SCALE, s.max_wheel_speed);
    TEST_ASSERT_EQUAL_FLOAT(base.drive_torque * RUN_GEAR_TORQUE_SCALE, s.drive_torque);
    s = run_spec(&base, bit(UPG_WHEELS));
    TEST_ASSERT_EQUAL_FLOAT(RUN_WIDE_WHEEL_X, s.wheel_x);
    TEST_ASSERT_EQUAL_FLOAT(RUN_WIDE_WHEEL_FRICTION, s.wheel_friction);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, TREB_DEG(RUN_WIDE_MAX_STEER_DEG), s.max_steer);
    s = run_spec(&base, bit(UPG_LENS));
    TEST_ASSERT_EQUAL_FLOAT(base.pickup_radius * RUN_LENS_PICKUP_SCALE, s.pickup_radius);
    s = run_spec(&base, bit(UPG_RACK));
    TEST_ASSERT_EQUAL_INT(base.cargo_capacity + RUN_RACK_CAPACITY, s.cargo_capacity);
    TEST_ASSERT_EQUAL_FLOAT(RUN_RACK_MASS, s.extra_chassis_mass);
}
