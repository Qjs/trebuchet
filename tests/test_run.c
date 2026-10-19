#include "world/run.h"
#include "unity.h"

#include <math.h>
#include <string.h>

void test_run_start_resets(void) {
    Run r = {.island = 4, .scrap = 99, .score = 1234, .level = {2, 1}, .this_visit = {1}};
    run_start(&r, 1u, RUN_CAMPAIGN);
    TEST_ASSERT_EQUAL_INT(1, r.island);
    TEST_ASSERT_EQUAL_INT(0, r.scrap);
    TEST_ASSERT_EQUAL_INT(0, r.score);
    for (int i = 0; i < UPG_COUNT; ++i) {
        TEST_ASSERT_EQUAL_INT(0, r.level[i]);
    }
    TEST_ASSERT_EQUAL_INT(0, run_mass_used(&r));
    TEST_ASSERT_EQUAL_INT(RUN_CHASSIS_CAPACITY, run_mass_capacity(&r));
}

void test_run_level_costs_escalate(void) {
    /* The approved price ladders: base * growth^(k-1), rounded to 5. */
    static const int CW[6] = {90, 135, 205, 305, 455, 685};
    static const int RACK[6] = {50, 70, 100, 135, 190, 270};
    for (int k = 1; k <= 6; ++k) {
        TEST_ASSERT_EQUAL_INT(CW[k - 1], run_level_cost(UPG_COUNTERWEIGHT, k));
        TEST_ASSERT_EQUAL_INT(RACK[k - 1], run_level_cost(UPG_RACK, k));
    }
    TEST_ASSERT_EQUAL_INT(490, run_level_cost(UPG_CHASSIS, 4));
}

void test_run_buy_levels_until_max(void) {
    Run r;
    run_start(&r, 1u, RUN_CAMPAIGN);
    r.scrap = 100000;
    int spent = 0;
    for (int k = 1; k <= UPGRADES[UPG_LENS].max_level; ++k) {
        spent += run_next_cost(&r, UPG_LENS);
        TEST_ASSERT_TRUE(run_buy(&r, UPG_LENS));
        TEST_ASSERT_EQUAL_INT(k, r.level[UPG_LENS]);
    }
    TEST_ASSERT_EQUAL_INT(100000 - spent, r.scrap);
    TEST_ASSERT_EQUAL_INT(RUN_BUY_MAX, run_buy_block(&r, UPG_LENS));
    TEST_ASSERT_FALSE(run_buy(&r, UPG_LENS));
    TEST_ASSERT_EQUAL_INT(0, run_next_cost(&r, UPG_LENS));
}

void test_run_buy_needs_scrap(void) {
    Run r;
    run_start(&r, 1u, RUN_CAMPAIGN);
    r.scrap = run_level_cost(UPG_GEARING, 1) - 1;
    TEST_ASSERT_EQUAL_INT(RUN_BUY_SCRAP, run_buy_block(&r, UPG_GEARING));
    r.scrap += 1;
    TEST_ASSERT_TRUE(run_buy(&r, UPG_GEARING));
    TEST_ASSERT_EQUAL_INT(0, r.scrap);
}

void test_run_mass_budget_and_chassis(void) {
    Run r;
    run_start(&r, 1u, RUN_CAMPAIGN);
    r.scrap = 100000;
    for (int k = 0; k < 6; ++k) {
        TEST_ASSERT_TRUE(run_buy(&r, UPG_RACK)); /* 6 */
    }
    TEST_ASSERT_TRUE(run_buy(&r, UPG_ARM));
    TEST_ASSERT_TRUE(run_buy(&r, UPG_ARM)); /* 8: full */
    TEST_ASSERT_EQUAL_INT(RUN_BUY_MASS, run_buy_block(&r, UPG_COUNTERWEIGHT));
    TEST_ASSERT_TRUE(run_buy(&r, UPG_GEARING)); /* massless still fits */
    TEST_ASSERT_TRUE(run_buy(&r, UPG_CHASSIS));
    TEST_ASSERT_EQUAL_INT(RUN_CHASSIS_CAPACITY + RUN_CHASSIS_CAPACITY_PER_LEVEL, run_mass_capacity(&r));
    TEST_ASSERT_TRUE(run_buy(&r, UPG_COUNTERWEIGHT)); /* 9 of 11 */
    /* Removing the chassis level now would leave the build over budget. */
    TEST_ASSERT_FALSE(run_refund(&r, UPG_CHASSIS));
    TEST_ASSERT_TRUE(run_refund(&r, UPG_COUNTERWEIGHT));
    TEST_ASSERT_TRUE(run_refund(&r, UPG_CHASSIS));
}

void test_run_refund_only_this_visit(void) {
    Run r;
    run_start(&r, 1u, RUN_CAMPAIGN);
    r.scrap = 1000;
    TEST_ASSERT_TRUE(run_buy(&r, UPG_RACK));
    run_begin_visit(&r);
    TEST_ASSERT_FALSE(run_refund(&r, UPG_RACK)); /* bought last visit: permanent */
    TEST_ASSERT_TRUE(run_buy(&r, UPG_RACK));
    TEST_ASSERT_TRUE(run_buy(&r, UPG_RACK));
    int before = r.scrap;
    TEST_ASSERT_TRUE(run_refund(&r, UPG_RACK)); /* the latest level: 3 */
    TEST_ASSERT_EQUAL_INT(before + run_level_cost(UPG_RACK, 3), r.scrap);
    TEST_ASSERT_TRUE(run_refund(&r, UPG_RACK));
    TEST_ASSERT_FALSE(run_refund(&r, UPG_RACK));
    TEST_ASSERT_EQUAL_INT(1, r.level[UPG_RACK]);
}

void test_run_award_minimal_win(void) {
    Run r;
    run_start(&r, 1u, RUN_CAMPAIGN);
    IslandStats st = {.shots_fired = 4, .topple_shot_range = 90.0f, .seconds = RUN_PAR_SECONDS + 1.0f};
    RewardLine lines[REWARD_COUNT];
    int n = run_award(&r, &st, lines);
    TEST_ASSERT_EQUAL_INT(1, n);
    TEST_ASSERT_EQUAL_INT(REWARD_CLEARED, lines[0].id);
    TEST_ASSERT_EQUAL_INT(REWARDS[REWARD_CLEARED].scrap, r.scrap);
    TEST_ASSERT_EQUAL_INT(REWARDS[REWARD_CLEARED].score, r.score);
}

void test_run_award_rammed_pays_nothing(void) {
    Run r;
    run_start(&r, 1u, RUN_CAMPAIGN);
    IslandStats st = {.shots_fired = 1, .toppled_by_first = true, .seconds = 30.0f, .stones_in_cargo = 2,
                      .caches_found = 1, .rammed = true};
    RewardLine lines[REWARD_COUNT];
    TEST_ASSERT_EQUAL_INT(0, run_award(&r, &st, lines));
    TEST_ASSERT_EQUAL_INT(0, r.scrap);
    TEST_ASSERT_EQUAL_INT(0, r.score);
}

void test_run_award_all_bonuses(void) {
    Run r;
    run_start(&r, 1u, RUN_CAMPAIGN);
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

void test_run_spec_identity_and_levels(void) {
    TrebuchetSpec base = trebuchet_default_spec();
    Run r;
    run_start(&r, 1u, RUN_CAMPAIGN);
    TrebuchetSpec none = run_spec(&base, &r);
    TEST_ASSERT_EQUAL_MEMORY(&base, &none, sizeof base);

    r.level[UPG_COUNTERWEIGHT] = 3;
    r.level[UPG_ARM] = 2;
    r.level[UPG_GEARING] = 4;
    r.level[UPG_WHEELS] = 2;
    r.level[UPG_RACK] = 5;
    r.level[UPG_LENS] = 1;
    r.level[UPG_CHASSIS] = 2;
    TrebuchetSpec s = run_spec(&base, &r);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, base.motor_torque * (1.0f + 3.0f * RUN_CW_TORQUE_PER_LEVEL), s.motor_torque);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, base.counterweight_half + 3.0f * RUN_CW_HALF_PER_LEVEL, s.counterweight_half);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, base.arm_length + 2.0f * RUN_ARM_PER_LEVEL, s.arm_length);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, base.max_wheel_speed * (1.0f + 4.0f * RUN_GEAR_SPEED_PER_LEVEL), s.max_wheel_speed);
    TEST_ASSERT_FLOAT_WITHIN(1.0f, base.drive_torque * (1.0f - 4.0f * RUN_GEAR_TORQUE_PER_LEVEL), s.drive_torque);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, base.wheel_x + 2.0f * RUN_WHEEL_X_PER_LEVEL, s.wheel_x);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, base.wheel_friction + 2.0f * RUN_WHEEL_FRICTION_PER_LEVEL, s.wheel_friction);
    TEST_ASSERT_FLOAT_WITHIN(1e-5f, base.max_steer - TREB_DEG(2.0f * RUN_WHEEL_STEER_DEG_PER_LEVEL), s.max_steer);
    TEST_ASSERT_EQUAL_INT(base.cargo_capacity + 5 * RUN_RACK_SLOTS_PER_LEVEL, s.cargo_capacity);
    TEST_ASSERT_FLOAT_WITHIN(1e-3f, 5.0f * RUN_RACK_MASS_PER_LEVEL + 2.0f * RUN_CHASSIS_MASS_PER_LEVEL,
                             s.extra_chassis_mass);
    TEST_ASSERT_FLOAT_WITHIN(1e-4f, base.pickup_radius * (1.0f + RUN_LENS_PICKUP_PER_LEVEL), s.pickup_radius);
    TEST_ASSERT_EQUAL_FLOAT(RUN_LENS_REVEAL_PER_LEVEL, run_lens_reveal(&r));
}

void test_run_tiers_every_island(void) {
    Run r;
    run_start(&r, 1u, RUN_CAMPAIGN);
    for (int i = 1; i <= 5; ++i) {
        TEST_ASSERT_EQUAL_INT(i, run_tier(&r));
        run_next_island(&r, NULL);
    }
}

void test_run_award_scales_with_tier(void) {
    Run r;
    run_start(&r, 1u, RUN_CAMPAIGN);
    r.island = 5; /* tier 5 */
    IslandStats st = {.shots_fired = 3, .seconds = RUN_PAR_SECONDS + 1.0f, .caches_found = 1};
    RewardLine lines[REWARD_COUNT];
    int n = run_award(&r, &st, lines);
    TEST_ASSERT_EQUAL_INT(2, n);
    float mult = 1.0f + 4.0f * RUN_TIER_REWARD_STEP;
    TEST_ASSERT_EQUAL_INT((int)lroundf((float)REWARDS[REWARD_CLEARED].scrap * mult), lines[0].scrap);
    TEST_ASSERT_EQUAL_INT((int)lroundf((float)REWARDS[REWARD_CACHE].score * mult), lines[1].score);
    TEST_ASSERT_EQUAL_INT(lines[0].scrap + lines[1].scrap, r.scrap);
}

void test_run_castle_grows_every_island(void) {
    Run r;
    run_start(&r, 7u, RUN_CAMPAIGN);
    CastleGenome base = castle_genome_base();
    TEST_ASSERT_EQUAL_MEMORY(&base, &r.castle, sizeof base);
    for (int i = 0; i < 3; ++i) {
        CastleGenome before = r.castle;
        CastleMutationLog preview_log;
        CastleGenome preview = run_preview_next_castle(&r, &preview_log);
        CastleMutationLog log;
        run_next_island(&r, &log);
        TEST_ASSERT_GREATER_THAN_INT(0, log.count);
        TEST_ASSERT_TRUE(memcmp(&before, &r.castle, sizeof before) != 0);
        TEST_ASSERT_EQUAL_INT(preview_log.count, log.count);
        TEST_ASSERT_EQUAL_MEMORY(&preview, &r.castle, sizeof preview); /* the workshop preview is what you get */
    }
    run_start(&r, 7u, RUN_CAMPAIGN);
    TEST_ASSERT_EQUAL_MEMORY(&base, &r.castle, sizeof base); /* a new run starts over */
}

void test_run_jump_to_tier_matches_lineage(void) {
    Run played;
    run_start(&played, 9u, RUN_CAMPAIGN);
    for (int i = 0; i < 4; ++i) {
        run_next_island(&played, NULL); /* islands 2..5: tiers 2..5 */
    }
    Run jumped;
    run_start(&jumped, 9u, RUN_CAMPAIGN);
    run_jump_to_tier(&jumped, 5);
    TEST_ASSERT_EQUAL_INT(5, jumped.island);
    TEST_ASSERT_EQUAL_INT(5, run_tier(&jumped));
    TEST_ASSERT_EQUAL_MEMORY(&played.castle, &jumped.castle, sizeof played.castle);
}

void test_run_campaign_ends_at_its_last_island(void) {
    Run r;
    run_start(&r, 3u, RUN_CAMPAIGN);
    for (int i = 1; i < RUN_CAMPAIGN_ISLANDS; ++i) {
        TEST_ASSERT_FALSE(run_campaign_won(&r));
        r.island = i + 1;
    }
    TEST_ASSERT_TRUE(run_campaign_won(&r));
    run_keep_going(&r);
    TEST_ASSERT_EQUAL_INT(RUN_ENDLESS, r.mode);
    TEST_ASSERT_TRUE(r.campaign_cleared);
    TEST_ASSERT_FALSE(run_campaign_won(&r));
    Run e;
    run_start(&e, 3u, RUN_ENDLESS);
    e.island = RUN_CAMPAIGN_ISLANDS;
    TEST_ASSERT_FALSE(run_campaign_won(&e)); /* endless has no finish */
}
