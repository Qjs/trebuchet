#include "unity.h"

void setUp(void) {}
void tearDown(void) {}

/* test_rng.c */
void test_rng_repeats_sequence_for_same_seed(void);
void test_rng_differs_for_different_seeds(void);
void test_rng_f32_in_unit_range(void);
/* test_physics.c */
void test_physics_box_rests_on_flat_ground(void);
void test_physics_terrain_columns_follow_x(void);
/* test_trebuchet.c */
void test_trebuchet_settles_on_flat_ground(void);
void test_trebuchet_throttle_drives_forward(void);
void test_trebuchet_reverse_drives_backward(void);
void test_trebuchet_steer_left_turns_toward_positive_x(void);
void test_trebuchet_brace_holds_position(void);
void test_trebuchet_arm_rests_at_cocked_angle(void);
void test_trebuchet_loads_stone_of_requested_mass(void);
void test_trebuchet_unload_removes_stone(void);
void test_trebuchet_cannot_unload_while_swinging(void);
void test_trebuchet_preview_tracks_stone_mass(void);
void test_trebuchet_fire_requires_loaded_stone(void);
void test_trebuchet_full_power_throw_lands_far(void);
void test_trebuchet_braced_throw_keeps_chassis_still(void);
void test_trebuchet_stone_despawns_and_arm_recocks(void);
void test_trebuchet_yaw_nudge_rotates_braced_rig(void);
void test_trebuchet_predicted_velocity_matches_geometry(void);
void test_trebuchet_legs_deploy_and_stow(void);
void test_trebuchet_fire_waits_for_planted_legs(void);
void test_trebuchet_throttle_ignored_until_legs_stowed(void);
void test_trebuchet_shot_log_marks_ground_impact(void);
void test_castle_stands_on_its_own(void);
void test_castle_tilted_block_reports_toppled(void);
void test_castle_dropped_block_reports_toppled(void);
void test_castle_crown_shares_keep_body(void);
void test_castle_topples_from_descending_mid_hit(void);
void test_castle_topples_from_level_low_hit(void);
void test_castle_survives_weak_hit(void);
void test_island_same_seed_is_identical(void);
void test_island_different_seeds_differ(void);
void test_island_heights_in_range_with_land_and_sea(void);
void test_island_height_at_matches_grid_points(void);
void test_island_flatten_pad_levels_center(void);
void test_island_terrain_desc_matches_grid(void);
void test_placement_finds_a_valid_layout(void);
void test_placement_is_deterministic(void);
/* test_match.c */
void test_match_starts_driving(void);
void test_match_brace_toggles_aiming(void);
void test_match_fire_ignored_while_driving(void);
void test_match_fire_release_flight_then_aiming(void);
void test_match_out_of_ammo_after_grace(void);
void test_match_topple_during_grace_wins(void);
void test_match_sunk_loses_from_driving(void);
void test_match_won_is_terminal(void);
void test_match_next_seed(void);
void test_trebuchet_resting_on_seabed_is_sunk(void);
void test_trebuchet_on_dry_ground_is_not_sunk(void);
void test_match_sunk_during_firing_loses(void);
void test_match_sunk_during_flight_loses(void);
void test_match_brace_ignored_while_firing(void);
void test_match_brace_ignored_while_flight(void);
void test_match_flight_end_goes_collecting_when_island_has_stones(void);
void test_match_restart_allowed_in_driving_and_aiming(void);
void test_match_restart_blocked_in_firing_and_flight(void);
void test_match_restart_keeps_seed_unless_won(void);
void test_integration_trebuchet_and_castle_hold_still_on_island(void);
void test_shot_log_begin_clears_previous_shot(void);
void test_shot_log_sample_kinematics_and_energy(void);
void test_shot_log_ignores_samples_after_end(void);
void test_shot_log_stops_at_capacity(void);
void test_shot_log_clear_empties_and_stops(void);
void test_shot_log_marks_first_impact(void);
void test_island_map_uv_hits_texel_centers(void);
/* test_cargo.c */
void test_cargo_respects_capacity(void);
void test_cargo_capacity_is_clamped(void);
void test_cargo_cycle_wraps(void);
void test_cargo_take_selected_removes_and_clamps(void);
/* test_scatter.c */
void test_scatter_is_deterministic(void);
void test_scatter_stones_respect_rules(void);
void test_scatter_nearest_stone_and_remove(void);
void test_scatter_tree_trunk_blocks_trebuchet(void);
/* @@DECLS@@ */

int main(void) {
    UNITY_BEGIN();
    RUN_TEST(test_rng_repeats_sequence_for_same_seed);
    RUN_TEST(test_rng_differs_for_different_seeds);
    RUN_TEST(test_rng_f32_in_unit_range);
    RUN_TEST(test_physics_box_rests_on_flat_ground);
    RUN_TEST(test_physics_terrain_columns_follow_x);
    RUN_TEST(test_trebuchet_settles_on_flat_ground);
    RUN_TEST(test_trebuchet_throttle_drives_forward);
    RUN_TEST(test_trebuchet_reverse_drives_backward);
    RUN_TEST(test_trebuchet_steer_left_turns_toward_positive_x);
    RUN_TEST(test_trebuchet_brace_holds_position);
    RUN_TEST(test_trebuchet_arm_rests_at_cocked_angle);
    RUN_TEST(test_trebuchet_loads_stone_of_requested_mass);
    RUN_TEST(test_trebuchet_unload_removes_stone);
    RUN_TEST(test_trebuchet_cannot_unload_while_swinging);
    RUN_TEST(test_trebuchet_preview_tracks_stone_mass);
    RUN_TEST(test_trebuchet_fire_requires_loaded_stone);
    RUN_TEST(test_trebuchet_full_power_throw_lands_far);
    RUN_TEST(test_trebuchet_braced_throw_keeps_chassis_still);
    RUN_TEST(test_trebuchet_stone_despawns_and_arm_recocks);
    RUN_TEST(test_trebuchet_yaw_nudge_rotates_braced_rig);
    RUN_TEST(test_trebuchet_predicted_velocity_matches_geometry);
    RUN_TEST(test_trebuchet_legs_deploy_and_stow);
    RUN_TEST(test_trebuchet_fire_waits_for_planted_legs);
    RUN_TEST(test_trebuchet_throttle_ignored_until_legs_stowed);
    RUN_TEST(test_trebuchet_shot_log_marks_ground_impact);
    RUN_TEST(test_castle_stands_on_its_own);
    RUN_TEST(test_castle_tilted_block_reports_toppled);
    RUN_TEST(test_castle_dropped_block_reports_toppled);
    RUN_TEST(test_castle_crown_shares_keep_body);
    RUN_TEST(test_castle_topples_from_descending_mid_hit);
    RUN_TEST(test_castle_topples_from_level_low_hit);
    RUN_TEST(test_castle_survives_weak_hit);
    RUN_TEST(test_island_same_seed_is_identical);
    RUN_TEST(test_island_different_seeds_differ);
    RUN_TEST(test_island_heights_in_range_with_land_and_sea);
    RUN_TEST(test_island_height_at_matches_grid_points);
    RUN_TEST(test_island_flatten_pad_levels_center);
    RUN_TEST(test_island_terrain_desc_matches_grid);
    RUN_TEST(test_placement_finds_a_valid_layout);
    RUN_TEST(test_placement_is_deterministic);
    RUN_TEST(test_match_starts_driving);
    RUN_TEST(test_match_brace_toggles_aiming);
    RUN_TEST(test_match_fire_ignored_while_driving);
    RUN_TEST(test_match_fire_release_flight_then_aiming);
    RUN_TEST(test_match_out_of_ammo_after_grace);
    RUN_TEST(test_match_topple_during_grace_wins);
    RUN_TEST(test_match_sunk_loses_from_driving);
    RUN_TEST(test_match_won_is_terminal);
    RUN_TEST(test_match_next_seed);
    RUN_TEST(test_trebuchet_resting_on_seabed_is_sunk);
    RUN_TEST(test_trebuchet_on_dry_ground_is_not_sunk);
    RUN_TEST(test_match_sunk_during_firing_loses);
    RUN_TEST(test_match_sunk_during_flight_loses);
    RUN_TEST(test_match_brace_ignored_while_firing);
    RUN_TEST(test_match_brace_ignored_while_flight);
    RUN_TEST(test_match_flight_end_goes_collecting_when_island_has_stones);
    RUN_TEST(test_match_restart_allowed_in_driving_and_aiming);
    RUN_TEST(test_match_restart_blocked_in_firing_and_flight);
    RUN_TEST(test_match_restart_keeps_seed_unless_won);
    RUN_TEST(test_integration_trebuchet_and_castle_hold_still_on_island);
    RUN_TEST(test_shot_log_begin_clears_previous_shot);
    RUN_TEST(test_shot_log_sample_kinematics_and_energy);
    RUN_TEST(test_shot_log_ignores_samples_after_end);
    RUN_TEST(test_shot_log_stops_at_capacity);
    RUN_TEST(test_shot_log_clear_empties_and_stops);
    RUN_TEST(test_shot_log_marks_first_impact);
    RUN_TEST(test_island_map_uv_hits_texel_centers);
    RUN_TEST(test_cargo_respects_capacity);
    RUN_TEST(test_cargo_capacity_is_clamped);
    RUN_TEST(test_cargo_cycle_wraps);
    RUN_TEST(test_cargo_take_selected_removes_and_clamps);
    RUN_TEST(test_scatter_is_deterministic);
    RUN_TEST(test_scatter_stones_respect_rules);
    RUN_TEST(test_scatter_nearest_stone_and_remove);
    RUN_TEST(test_scatter_tree_trunk_blocks_trebuchet);
    /* @@RUNS@@ */
    return UNITY_END();
}
