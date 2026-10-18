#include "world/match.h"
#include "unity.h"

static MatchInput idle_input(void) {
    MatchInput in = {0};
    in.ammo_left = 5;
    return in;
}

static void to_flight(Match *m) {
    MatchInput in = idle_input();
    in.brace_toggled = true;
    match_update(m, &in, 0.016f);
    in = idle_input();
    in.fire_pressed = true;
    match_update(m, &in, 0.016f);
    in = idle_input();
    in.stone_released = true;
    in.stone_active = true;
    match_update(m, &in, 0.016f);
}

void test_match_starts_driving(void) {
    Match m;
    match_start(&m, 9u);
    TEST_ASSERT_EQUAL_INT(MATCH_DRIVING, m.state);
    TEST_ASSERT_EQUAL_INT(LOSE_NONE, m.lose_reason);
    TEST_ASSERT_EQUAL_UINT32(9u, m.seed);
}

void test_match_brace_toggles_aiming(void) {
    Match m;
    match_start(&m, 1u);
    MatchInput in = idle_input();
    in.brace_toggled = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_AIMING, m.state);
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_DRIVING, m.state);
}

void test_match_fire_ignored_while_driving(void) {
    Match m;
    match_start(&m, 1u);
    MatchInput in = idle_input();
    in.fire_pressed = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_DRIVING, m.state);
}

void test_match_fire_release_flight_then_aiming(void) {
    Match m;
    match_start(&m, 1u);
    to_flight(&m);
    TEST_ASSERT_EQUAL_INT(MATCH_FLIGHT, m.state);
    MatchInput in = idle_input();
    in.stone_active = true;
    match_update(&m, &in, 0.5f);
    TEST_ASSERT_EQUAL_INT(MATCH_FLIGHT, m.state);
    in.stone_active = false;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_AIMING, m.state);
}

void test_match_out_of_ammo_after_grace(void) {
    Match m;
    match_start(&m, 1u);
    to_flight(&m);
    MatchInput in = idle_input();
    in.ammo_left = 0;
    in.stone_active = false;
    match_update(&m, &in, 2.9f);
    TEST_ASSERT_EQUAL_INT(MATCH_FLIGHT, m.state);
    match_update(&m, &in, 0.2f);
    TEST_ASSERT_EQUAL_INT(MATCH_LOST, m.state);
    TEST_ASSERT_EQUAL_INT(LOSE_OUT_OF_AMMO, m.lose_reason);
}

void test_match_flight_end_goes_collecting_when_island_has_stones(void) {
    Match m;
    match_start(&m, 1u);
    to_flight(&m);
    MatchInput in = idle_input();
    in.ammo_left = 0;
    in.stones_remaining = 0;
    in.stone_active = false;
    match_update(&m, &in, 2.0f); /* accumulates grace, still within it */
    TEST_ASSERT_EQUAL_INT(MATCH_FLIGHT, m.state);
    in.stones_remaining = 4;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_DRIVING, m.state);
    TEST_ASSERT_EQUAL_FLOAT(0.0f, m.grace_timer);
}

void test_match_restart_allowed_in_driving_and_aiming(void) {
    Match m;
    match_start(&m, 5u);
    TEST_ASSERT_TRUE(match_can_restart(&m));
    MatchInput in = idle_input();
    in.brace_toggled = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_AIMING, m.state);
    TEST_ASSERT_TRUE(match_can_restart(&m));
}

void test_match_restart_blocked_in_firing_and_flight(void) {
    Match m;
    match_start(&m, 5u);
    MatchInput in = idle_input();
    in.brace_toggled = true;
    match_update(&m, &in, 0.016f);
    in = idle_input();
    in.fire_pressed = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_FIRING, m.state);
    TEST_ASSERT_FALSE(match_can_restart(&m));
    in = idle_input();
    in.stone_released = true;
    in.stone_active = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_FLIGHT, m.state);
    TEST_ASSERT_FALSE(match_can_restart(&m));
}

void test_match_restart_keeps_seed_unless_won(void) {
    Match m;
    match_start(&m, 5u);
    TEST_ASSERT_EQUAL_UINT32(5u, match_next_seed(&m));
    MatchInput in = idle_input();
    in.brace_toggled = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_UINT32(5u, match_next_seed(&m));
}

void test_match_topple_during_grace_wins(void) {
    Match m;
    match_start(&m, 1u);
    to_flight(&m);
    MatchInput in = idle_input();
    in.ammo_left = 0;
    match_update(&m, &in, 2.0f);
    in.castle_toppled = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_WON, m.state);
}

void test_match_sunk_loses_from_driving(void) {
    Match m;
    match_start(&m, 1u);
    MatchInput in = idle_input();
    in.trebuchet_sunk = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_LOST, m.state);
    TEST_ASSERT_EQUAL_INT(LOSE_SUNK, m.lose_reason);
}

void test_match_won_is_terminal(void) {
    Match m;
    match_start(&m, 1u);
    MatchInput in = idle_input();
    in.castle_toppled = true;
    match_update(&m, &in, 0.016f);
    in = idle_input();
    in.trebuchet_sunk = true;
    in.brace_toggled = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_WON, m.state);
}

void test_match_next_seed(void) {
    Match m;
    match_start(&m, 41u);
    MatchInput in = idle_input();
    in.castle_toppled = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_UINT32(42u, match_next_seed(&m));

    match_start(&m, 41u);
    in = idle_input();
    in.trebuchet_sunk = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_UINT32(41u, match_next_seed(&m));
}

static void to_firing(Match *m) {
    MatchInput in = idle_input();
    in.brace_toggled = true;
    match_update(m, &in, 0.016f);
    in = idle_input();
    in.fire_pressed = true;
    match_update(m, &in, 0.016f);
}

void test_match_sunk_during_firing_loses(void) {
    Match m;
    match_start(&m, 1u);
    to_firing(&m);
    TEST_ASSERT_EQUAL_INT(MATCH_FIRING, m.state);
    MatchInput in = idle_input();
    in.trebuchet_sunk = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_LOST, m.state);
    TEST_ASSERT_EQUAL_INT(LOSE_SUNK, m.lose_reason);
}

void test_match_sunk_during_flight_loses(void) {
    Match m;
    match_start(&m, 1u);
    to_flight(&m);
    TEST_ASSERT_EQUAL_INT(MATCH_FLIGHT, m.state);
    MatchInput in = idle_input();
    in.stone_active = true;
    in.trebuchet_sunk = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_LOST, m.state);
    TEST_ASSERT_EQUAL_INT(LOSE_SUNK, m.lose_reason);
}

void test_match_brace_ignored_while_firing(void) {
    Match m;
    match_start(&m, 1u);
    to_firing(&m);
    MatchInput in = idle_input();
    in.brace_toggled = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_FIRING, m.state);
}

void test_match_brace_ignored_while_flight(void) {
    Match m;
    match_start(&m, 1u);
    to_flight(&m);
    MatchInput in = idle_input();
    in.brace_toggled = true;
    in.stone_active = true;
    match_update(&m, &in, 0.016f);
    TEST_ASSERT_EQUAL_INT(MATCH_FLIGHT, m.state);
}

void test_match_rescue_returns_to_driving(void) {
    Match m;
    match_start(&m, 1u);
    m.state = MATCH_AIMING;
    match_rescue(&m);
    TEST_ASSERT_EQUAL_INT(MATCH_DRIVING, m.state);
    m.state = MATCH_FLIGHT;
    match_rescue(&m);
    TEST_ASSERT_EQUAL_INT(MATCH_FLIGHT, m.state);
    m.state = MATCH_WON;
    match_rescue(&m);
    TEST_ASSERT_EQUAL_INT(MATCH_WON, m.state);
}
