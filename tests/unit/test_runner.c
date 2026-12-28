#include "test_helpers.h"
#include "all_unit.h"
#include "fixtures.h"
#include <stdio.h>
#include "rules_state.h"
#include <string.h>

int tests_run = 0;
int tests_failed = 0;

// Test fixture creation
int test_fixture_super_inning_setup(void)
{
    GameSetup setup;
    fixture_create_super_inning(&setup, 0, 1, 0, 1);

    ASSERT_EQ(GAME_MODE_SUPER_INNING, setup.game_mode, "Should be super inning mode");
    ASSERT_EQ(0, setup.teams[0].club, "Team 1 should be 0");
    ASSERT_EQ(1, setup.teams[1].club, "Team 2 should be 1");
    ASSERT_EQ(0, setup.teams[0].control, "Team 1 should be player 1");
    ASSERT_EQ(1, setup.teams[1].control, "Team 2 should be player 2");
    ASSERT_EQ(4, setup.half_innings_in_period, "Should have 4 half-innings per period (2 full innings)");

    return TEST_PASSED;
}

int test_fixture_homerun_contest_setup(void)
{
    GameSetup setup;
    fixture_create_homerun_contest(&setup, 0, 1, 0, 1);

    ASSERT_EQ(GAME_MODE_HOMERUN_CONTEST, setup.game_mode, "Should be homerun contest mode");
    ASSERT_EQ(5, setup.contest_pairs, "Should have 5 batter/runner pairs (first round)");

    // Check that batters and runners are set correctly
    // Batters: indices 0-4, Runners: indices 5-9
    ASSERT_EQ(0, setup.teams[0].contest_line_up[0][0], "First team batter 0");
    ASSERT_EQ(5, setup.teams[0].contest_line_up[1][0], "First team runner 5");
    ASSERT_EQ(4, setup.teams[0].contest_line_up[0][4], "First team batter 4 (last)");
    ASSERT_EQ(9, setup.teams[0].contest_line_up[1][4], "First team runner 9 (last)");

    return TEST_PASSED;
}

int test_fixture_season_final_super_inning_setup(void)
{
    GameSetup setup;
    memset(&setup, 0xA5, sizeof(setup));
    fixture_create_season_final_super_inning(&setup, 0, 1, 0, 1);

    ASSERT_EQ(GAME_MODE_SUPER_INNING, setup.game_mode, "Should be super inning mode");
    ASSERT_EQ(4, setup.half_innings_in_period, "Should have 4 half-innings per period");
    ASSERT_EQ(0, setup.contest_pairs, "Zero-init must clear contest_pairs");
    ASSERT_EQ(0, setup.teams[0].contest_line_up[0][0], "Zero-init must clear the contest line-ups");

    return TEST_PASSED;
}

int test_fixture_arg_parsing(void)
{
    char* argv[] = {"program", "--fixture", "super-inning", "--team1", "2", "--team2", "3"};
    int argc = 7;
    FixtureRequest request;

    int result = fixture_parse_args(argc, argv, &request);

    ASSERT_EQ(1, result, "Should detect fixture flag");
    ASSERT_EQ(1, request.enabled, "Fixture should be enabled");
    ASSERT_STR_EQ("super-inning", request.name, "Fixture name should match");
    ASSERT_EQ(2, request.team1, "Team 1 should be 2");
    ASSERT_EQ(3, request.team2, "Team 2 should be 3");

    return TEST_PASSED;
}

int main(int argc, char* argv[])
{
    printf("========================================\n");
    printf("PNB Test Suite (No Graphics)\n");
    printf("========================================\n\n");

    // Base Logic tests (Milestone 7 helpers)
    RUN_TEST(test_base_sequence);
    RUN_TEST(test_base_properties);
    RUN_TEST(test_base_comparisons);
    RUN_TEST(test_base_to_int_index);
    RUN_TEST(test_player_is_safe_from_fly);
    RUN_TEST(test_count_active_batting_players);
    RUN_TEST(test_official_field_bounds_and_etukaari);

    // Base Control tests
    RUN_TEST(test_get_base_controller);
    RUN_TEST(test_get_ball_at_base_index);
    RUN_TEST(test_players_stand_inside_their_bases);

    // Player Utils tests
    RUN_TEST(test_get_active_batter_index);
    RUN_TEST(test_player_identity_helpers);
    RUN_TEST(test_get_batting_team_index);
    RUN_TEST(test_batting_team_jokers_are_the_order_after_the_regulars);

    // Scoring Helpers tests
    RUN_TEST(test_should_period_end_last_half_inning_lead);
    RUN_TEST(test_should_period_end_last_half_inning_no_lead);
    RUN_TEST(test_should_period_end_mid_period);
    RUN_TEST(test_should_period_end_period1_last);
    RUN_TEST(test_should_period_end_period0_tiebreaker);
    RUN_TEST(test_should_period_end_super_inning);
    RUN_TEST(test_game_record_credits_players_by_identity_whatever_the_order);
    RUN_TEST(test_game_record_a_kunnari_is_its_batters_own);
    RUN_TEST(test_game_record_keeps_the_line_score_half_inning_by_half_inning);
    RUN_TEST(test_game_record_counts_contest_runs_in_no_players_line);
    RUN_TEST(test_game_record_keeps_the_deciding_run_after_many_tied_rounds);
    RUN_TEST(test_game_record_final_roles_use_the_last_played_half);
    RUN_TEST(test_should_period_end_homerun_contest);

    // Fixture tests
    RUN_TEST(test_fixture_super_inning_setup);
    RUN_TEST(test_fixture_homerun_contest_setup);
    RUN_TEST(test_fixture_season_final_super_inning_setup);
    RUN_TEST(test_fixture_arg_parsing);

    // Superpesis Season & Playoffs tests
    RUN_TEST(test_season_presets_and_schedule_even_and_odd);
    RUN_TEST(test_shortened_season_has_balanced_fixtures_and_saves_them);
    RUN_TEST(test_season_schema_three_keeps_its_fixtures_and_results);
    RUN_TEST(test_shortened_season_uses_no_head_to_head_for_an_incomplete_tied_group);
    RUN_TEST(test_season_draw_breaks_complete_ties);
    RUN_TEST(test_season_reports_do_not_reuse_the_next_draw);
    RUN_TEST(test_season_superpesis_points_and_all_six_tiebreakers);
    RUN_TEST(test_season_semifinal_reseeding_and_medals);
    RUN_TEST(test_season_playoffs_only_and_best_of_three);
    RUN_TEST(test_season_user_plays_every_game_of_their_series);
    RUN_TEST(test_hall_of_fame_records_each_season_once_and_round_trips);
    RUN_TEST(test_season_v5_random_id_and_clone_copy);
    RUN_TEST(test_season_matches_score_at_the_games_measured_rates);
    RUN_TEST(test_season_full_12_club_simulation_and_leaderboards);
    RUN_TEST(test_season_match_result_all_outcomes);
    RUN_TEST(test_season_days_hold_every_match_of_every_kind_of_season);

    // Match phase and on-screen labels
    RUN_TEST(test_match_phase_decodes_periods_super_inning_and_contest_rounds);
    RUN_TEST(test_match_phase_names_in_both_languages);
    RUN_TEST(test_team_label_names_the_club_and_numbers_only_a_mirror_match);

    // Batting Physics tests
    RUN_TEST(test_hit_speed_follows_power_and_rating);
    RUN_TEST(test_swing_loft_follows_the_declared_vertical);
    RUN_TEST(test_swing_geometry_stays_inside_its_acceptance_bands);
    RUN_TEST(test_swing_difficulty_rises_with_the_toss);
    RUN_TEST(test_batted_ball_velocity);

    // Pitching Physics tests
    RUN_TEST(test_pitch_velocity_from_aim);
    RUN_TEST(test_pitch_minimum_height_meets_rule_23_floor);
    RUN_TEST(test_throw_windup_frames_scale_with_power);

    // Collision Physics tests
    RUN_TEST(test_collision_resolve_boundaries_no_collision);
    RUN_TEST(test_collision_resolve_boundaries_z_front);
    RUN_TEST(test_collision_resolve_boundaries_z_back);
    RUN_TEST(test_collision_resolve_boundaries_x_right);
    RUN_TEST(test_collision_resolve_boundaries_x_left);
    RUN_TEST(test_collision_outer_obstacles_and_fielder_clamping);

    // Batting AI Strategy tests
    RUN_TEST(test_batting_strategy_decision_tree);
    RUN_TEST(test_should_change_batter);
    RUN_TEST(test_batter_seat_verdict_regular_in_turn);
    RUN_TEST(test_batter_seat_verdict_spent_order);
    RUN_TEST(test_batter_seat_verdict_jokers);
    RUN_TEST(test_choose_batter_preference);
    RUN_TEST(test_should_advance_on_loose_ball);
    RUN_TEST(test_calculate_ai_batting_angle);
    RUN_TEST(test_decide_swing_profiles);
    RUN_TEST(test_should_accept_free_walk_contest_last_pair_trailing_by_two);

    // Catching AI Strategy tests
    RUN_TEST(test_chase_point_outside_the_dead_zone_is_the_prediction);
    RUN_TEST(test_chase_point_inside_the_dead_zone_is_a_stop);
    RUN_TEST(test_carry_to_throw_point_walks_in_from_far_away);
    RUN_TEST(test_carry_to_throw_point_backs_out_when_too_close);
    RUN_TEST(test_carry_to_throw_point_standing_on_the_base_still_yields_a_throwable_spot);
    RUN_TEST(test_move_declaration_speaks_first_time_and_on_a_real_drift);
    RUN_TEST(test_move_declaration_heartbeat_restates_an_unchanged_destination);
    RUN_TEST(test_should_ai_throw_normal);
    RUN_TEST(test_should_ai_throw_replacer);
    RUN_TEST(test_should_ai_throw_baseman_to_own_cover);
    RUN_TEST(test_should_ai_drop_ball_scenario);

    RUN_TEST(test_determine_throw_target_base_advancing);
    RUN_TEST(test_determine_throw_target_base_retreating_and_pickoff);
    RUN_TEST(test_ai_throw_power_scales_with_distance);

    // Pitching AI Strategy tests
    RUN_TEST(test_decide_pitch_aim);

    // Rules Outs tests
    RUN_TEST(test_forced_out_at_first_base);
    RUN_TEST(test_safe_on_first_base);
    RUN_TEST(test_runner_at_different_base);
    RUN_TEST(test_forced_out_at_second_base);
    RUN_TEST(test_free_walk_protection);
    RUN_TEST(test_out_of_bounds_protection);

    // Rules Runs & Strikes tests
    RUN_TEST(test_is_regular_run);
    RUN_TEST(test_is_run_of_honor);
    RUN_TEST(test_is_displaced_run_of_honor_batter);
    RUN_TEST(test_determine_pitch_result_strike_and_ball_boundaries);
    RUN_TEST(test_batter_has_become_runner_permanently_threshold);
    RUN_TEST(test_contest_wrong_pitch_outcome_thresholds);
    RUN_TEST(test_designate_last_batter);
    RUN_TEST(test_is_last_batter_turn_reached);
    RUN_TEST(test_player_has_reached_final_resolution);
    RUN_TEST(test_advance_pitch_rights_round_trip);
    RUN_TEST(test_pitch_rights_after_foul_reset);

    RUN_TEST(test_rules_situation_pitch_hush);

    printf("\n--- Pure physics & geometry utilities ---\n");
    RUN_TEST(test_ball_carries_as_far_as_a_real_one);
    RUN_TEST(test_ball_view_drawn_ball_stays_visible);
    RUN_TEST(test_bounce_keeps_the_measured_speed);
    RUN_TEST(test_ball_rolls_as_on_a_hockey_turf);
    RUN_TEST(test_ball_lands_exactly_where_it_touches);
    RUN_TEST(test_a_prediction_is_what_then_happens);
    RUN_TEST(test_throw_comes_to_the_hands);
    RUN_TEST(test_ball_race_distance_from_rest);
    RUN_TEST(test_ball_race_ranks_closer_fielder_sooner_and_skips_ineligible);
    RUN_TEST(test_ball_race_waits_for_high_fly_to_descend);
    RUN_TEST(test_field_init_positions_geometry);
    RUN_TEST(test_field_boundary_point_along_rays_and_clamping);
    RUN_TEST(test_vec3_distances_and_thresholds);
    RUN_TEST(test_vec3_setters_and_adders);

    printf("\n--- RNG stream splitting (core/rng.c) ---\n");
    RUN_TEST(test_rng_split_parent_and_child_do_not_share_a_sequence);
    RUN_TEST(test_rng_split_siblings_are_independent);
    RUN_TEST(test_rng_split_child_stream_is_uniform);

    printf("\n--- Text layout, font atlas, i18n, and UI bounds ---\n");
    RUN_TEST(test_utf8_decoding_and_validation);
    RUN_TEST(test_font_atlas_loads_and_covers_nordic_glyphs);
    RUN_TEST(test_font_atlas_measure_and_chunked_quad_layout);
    RUN_TEST(test_text_layout_wrap_paragraphs_and_utf8_breaks);
    RUN_TEST(test_i18n_completeness_and_glyph_coverage);
    RUN_TEST(test_font_atlas_prefix_never_splits_a_character);
    RUN_TEST(test_ui_keyboard_types_names_like_a_physical_keyboard);

    printf("\n--- Matrix math, scene lighting & aspect-ratio viewport (core/mat4.c, core/scene_light.c) ---\n");
    RUN_TEST(test_mat4_trs_and_multiplication_order);
    RUN_TEST(test_mat4_projections_and_look_at);
    RUN_TEST(test_mat4_normal_matrix_handles_non_uniform_scale);
    RUN_TEST(test_scene_light_sun_dir_and_summer_evening);
    RUN_TEST(test_scene_light_eval_and_planar_shadow);

    printf("\n--- Procedural stadium, clear-view guarantee, textures, meshes & the crowd (stadium/) ---\n");
    RUN_TEST(test_stadium_clear_view_across_entire_field);
    RUN_TEST(test_stadium_seats_surround_the_sand);
    RUN_TEST(test_stadium_procedural_textures_and_scoreboard);
    RUN_TEST(test_stadium_meshes_and_crowd_vertices_integrity);

    printf("\n--- Every camera outside play as a reel of shots (game/camera_reels.c) ---\n");
    RUN_TEST(test_camera_reels_see_what_they_frame);
    RUN_TEST(test_camera_reels_drift_within_a_shot_and_cut_between);

    printf("\n--- Keybinding configuration & labels (core/key_config.c) ---\n");
    RUN_TEST(test_key_config_defaults_and_file_match);
    RUN_TEST(test_key_config_parse_overrides_and_fallbacks);
    RUN_TEST(test_key_config_labels_and_directions_format);
    RUN_TEST(test_key_config_rebind_swap_and_save_overlay_roundtrip);

    printf("\n--- Minimal XML parser & persistence hardening (core/tiny_xml.c) ---\n");
    RUN_TEST(test_tiny_xml_parses_elements_attrs_entities_and_comments);
    RUN_TEST(test_tiny_xml_rejects_malformed_and_corrupt_inputs);
    RUN_TEST(test_season_save_load_and_catalog_xml_roundtrip);
    RUN_TEST(test_dynamic_team_catalog_user_overrides_and_fallbacks);
    RUN_TEST(test_profile_clubs_overrides_tombstones_and_export_roundtrip);

    printf("\n--- Input edge detection, raw input, input profile, kit atlas, platform paths, and OBJ loader ---\n");
    RUN_TEST(test_input_rapid_release_repress_clears_released);
    RUN_TEST(test_input_logical_composes_keyboard_and_virtual_sources);
    RUN_TEST(test_raw_input_utf8_text_editing_and_xml_filtering);
    RUN_TEST(test_a_key_a_field_took_stays_the_fields_until_it_lifts);
    RUN_TEST(test_input_profile_pads_and_localized_labels);
    RUN_TEST(test_gamepad_deadzone_snapping_and_multi_pad_compaction);
    RUN_TEST(test_gamepad_slots_survive_disconnect_and_reconnect);
    RUN_TEST(test_input_router_mixed_devices_kb_slot_and_edges);
    RUN_TEST(test_kit_atlas_parsing_clash_and_uv_islands);
    RUN_TEST(test_platform_save_path_bounds);
    RUN_TEST(test_platform_path_for_people_shortens_home);
    RUN_TEST(test_settings_and_profile_migration_idempotent);
    RUN_TEST(test_a_source_that_goes_away_releases_nothing);
    RUN_TEST(test_log_ring_and_diagnostics_report);
    RUN_TEST(test_load_obj_formats_and_error_paths);

    printf("\n--- Normalized 2D pointer, scissor math, and pure UI layout ---\n");
    RUN_TEST(test_deck_offers_what_the_moment_allows);
    RUN_TEST(test_deck_controls_fit_a_finger_on_every_hand_held_screen);
    RUN_TEST(test_deck_a_finger_holds_what_it_pressed);
    RUN_TEST(test_deck_pad_points_at_bases_and_runs_eight_ways);
    RUN_TEST(test_deck_leaves_other_fingers_to_the_screen);
    RUN_TEST(test_hud_layout_keeps_every_figure_clear_on_every_screen);
    RUN_TEST(test_screen_design_frame_fills_every_surface);
    RUN_TEST(test_screen_readable_frame_keeps_a_unit_from_looking_small);
    RUN_TEST(test_screen_projection_is_composed_for_the_view);
    RUN_TEST(test_screen_point_and_scissor_roundtrip);
    RUN_TEST(test_pointer_tap_slop_never_under_a_finger);
    RUN_TEST(test_ui_metrics_floors_leave_the_desktop_and_lift_the_phone);
    RUN_TEST(test_pointer_latching_drag_slop_and_focus_reset);
    RUN_TEST(test_ui_button_scroll_list_and_tab_strip);
    RUN_TEST(test_ui_nav_and_spatial_focus);
    RUN_TEST(test_ui_screen_verbs_choose_step_lists_and_name_the_typist);
    RUN_TEST(test_ui_grid_folds_then_scrolls_and_walks_as_it_reads);
    RUN_TEST(test_ui_scaffold_gives_a_short_body_the_docks_row);
    RUN_TEST(test_ui_scaffold_keeps_still);
    RUN_TEST(test_ui_choice_row_and_scroll_focus);
    RUN_TEST(test_ui_table_columns);
    RUN_TEST(test_crowd_claps_a_round_for_each_ruling);
    RUN_TEST(test_crowd_never_stutters_into_a_second_round);
    RUN_TEST(test_crowd_applause_swells_and_fades_with_its_recording);
    RUN_TEST(test_crowd_celebrates_a_won_match_round_after_round);
    RUN_TEST(test_crowd_hushes_for_a_pitch);
    RUN_TEST(test_ball_view_marks_a_flight_by_its_kind);
    RUN_TEST(test_ball_view_trail_retracts_behind_a_caught_ball_and_a_reset_cuts);
    RUN_TEST(test_ball_view_throws_sand_only_where_the_ball_lands_on_the_field);
    RUN_TEST(test_ball_view_soft_shadow_lies_under_a_high_batted_ball_along_the_sun);
    RUN_TEST(test_body_skin_matches_blender_at_every_reference_frame);
    RUN_TEST(test_body_clip_sample_on_a_frame_is_that_frame_and_between_two_is_between);
    RUN_TEST(test_body_clip_a_loop_leads_from_its_last_frame_into_its_first);
    RUN_TEST(test_body_clip_a_single_motion_holds_its_ends);
    RUN_TEST(test_body_pose_blend_runs_from_one_pose_to_the_other_the_short_way);
    RUN_TEST(test_body_data_load_refuses_what_it_cannot_read);
    RUN_TEST(test_body_view_between_two_ticks_a_body_is_between_its_two_moments);
    RUN_TEST(test_body_view_a_change_of_clip_fades_from_where_the_body_was);
    RUN_TEST(test_body_view_a_fade_begun_inside_a_fade_starts_where_the_body_was);
    RUN_TEST(test_body_view_a_restart_fades_instead_of_sweeping_through_the_clip);
    RUN_TEST(test_body_view_a_loop_coming_round_its_end_moves_on);
    RUN_TEST(test_body_view_a_reset_cuts);
    RUN_TEST(test_body_view_a_windup_follows_the_engines_clock);
    RUN_TEST(test_body_view_a_winner_cheers_whenever_he_stands);
    RUN_TEST(test_body_view_a_batter_steps_as_he_walks_his_arc);
    RUN_TEST(test_body_view_an_ended_match_lets_a_fade_finish);
    RUN_TEST(test_body_view_a_body_carries_what_the_player_holds);
    RUN_TEST(test_body_view_stride_matches_distance_moved);

    printf("\n========================================\n");
    printf("Tests run: %d\n", tests_run);
    printf("Tests failed: %d\n", tests_failed);
    printf("========================================\n");

    return tests_failed;
}
