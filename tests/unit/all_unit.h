#ifndef ALL_UNIT_H
#define ALL_UNIT_H

// The unit tier's single aggregator — every unit test in one list, mirroring the other tiers'
// all_scenarios.h / all_scripted.h. A test is defined in its suite file (or, for the fixture
// tests, in test_runner.c itself) and run from test_runner.c's main.

// Base logic (rules_pure/base_logic.c — base algebra + rule predicates)
int test_base_sequence(void);
int test_base_properties(void);
int test_base_comparisons(void);
int test_base_to_int_index(void);
int test_player_is_safe_from_fly(void);
int test_count_active_batting_players(void);
int test_official_field_bounds_and_etukaari(void);

// Base control (rules_pure/base_control.c)
int test_get_base_controller(void);
int test_get_ball_at_base_index(void);
int test_players_stand_inside_their_bases(void);

// Player utils (rules_pure/player_utils.c)
int test_get_active_batter_index(void);
int test_player_identity_helpers(void);
int test_get_batting_team_index(void);
int test_batting_team_jokers_are_the_order_after_the_regulars(void);

// Scoring helpers (rules_pure/scoring_helpers.c — §8/§12 period cadence)
int test_should_period_end_last_half_inning_lead(void);
int test_should_period_end_last_half_inning_no_lead(void);
int test_should_period_end_mid_period(void);
int test_should_period_end_period1_last(void);
int test_should_period_end_period0_tiebreaker(void);
int test_should_period_end_super_inning(void);
int test_should_period_end_homerun_contest(void);

// The game's record (game_record.c)
int test_game_record_credits_players_by_identity_whatever_the_order(void);
int test_game_record_a_kunnari_is_its_batters_own(void);
int test_game_record_keeps_the_line_score_half_inning_by_half_inning(void);
int test_game_record_counts_contest_runs_in_no_players_line(void);
int test_game_record_keeps_the_deciding_run_after_many_tied_rounds(void);
int test_game_record_final_roles_use_the_last_played_half(void);

// Fixtures (core/fixtures.c; defined in test_runner.c)
int test_fixture_super_inning_setup(void);
int test_fixture_homerun_contest_setup(void);
int test_fixture_season_final_super_inning_setup(void);
int test_fixture_arg_parsing(void);

// Superpesis Season & Playoffs engine (season/season.c)
int test_season_presets_and_schedule_even_and_odd(void);
int test_shortened_season_has_balanced_fixtures_and_saves_them(void);
int test_season_schema_three_keeps_its_fixtures_and_results(void);
int test_shortened_season_uses_no_head_to_head_for_an_incomplete_tied_group(void);
int test_season_draw_breaks_complete_ties(void);
int test_season_reports_do_not_reuse_the_next_draw(void);
int test_season_superpesis_points_and_all_six_tiebreakers(void);
int test_season_semifinal_reseeding_and_medals(void);
int test_season_playoffs_only_and_best_of_three(void);
int test_season_user_plays_every_game_of_their_series(void);
int test_hall_of_fame_records_each_season_once_and_round_trips(void);
int test_season_v5_random_id_and_clone_copy(void);
int test_season_matches_score_at_the_games_measured_rates(void);
int test_season_full_12_club_simulation_and_leaderboards(void);
int test_season_match_result_all_outcomes(void);
int test_season_days_hold_every_match_of_every_kind_of_season(void);

// Match phase and on-screen labels (rules_pure/match_phase.c, core/match_labels.c)
int test_match_phase_decodes_periods_super_inning_and_contest_rounds(void);
int test_match_phase_names_in_both_languages(void);
int test_team_label_names_the_club_and_numbers_only_a_mirror_match(void);

// Batting physics (actions_pure/batting_physics.c)
int test_hit_speed_follows_power_and_rating(void);
int test_batted_ball_velocity(void);

// Pitching physics (actions_pure/pitching_physics.c)
int test_pitch_velocity_from_aim(void);
int test_pitch_minimum_height_meets_rule_23_floor(void);

// Throwing physics (actions_pure/throwing_physics.c)
int test_throw_windup_frames_scale_with_power(void);

// Collision physics (physics/collision.c)
int test_collision_resolve_boundaries_no_collision(void);
int test_collision_resolve_boundaries_z_front(void);
int test_collision_resolve_boundaries_z_back(void);
int test_collision_resolve_boundaries_x_right(void);
int test_collision_resolve_boundaries_x_left(void);
int test_collision_outer_obstacles_and_fielder_clamping(void);

// Batting AI strategy (ai_pure/batting_ai_strategy.c)
int test_batting_strategy_decision_tree(void);
int test_should_change_batter(void);
int test_batter_seat_verdict_regular_in_turn(void);
int test_batter_seat_verdict_spent_order(void);
int test_batter_seat_verdict_jokers(void);
int test_choose_batter_preference(void);
int test_should_advance_on_loose_ball(void);
int test_calculate_ai_batting_angle(void);
int test_decide_swing_profiles(void);
int test_should_accept_free_walk_contest_last_pair_trailing_by_two(void);

// Catching AI strategy (ai_pure/catching_ai_strategy.c)
int test_chase_point_outside_the_dead_zone_is_the_prediction(void);
int test_chase_point_inside_the_dead_zone_is_a_stop(void);
int test_carry_to_throw_point_walks_in_from_far_away(void);
int test_carry_to_throw_point_backs_out_when_too_close(void);
int test_carry_to_throw_point_standing_on_the_base_still_yields_a_throwable_spot(void);
int test_move_declaration_speaks_first_time_and_on_a_real_drift(void);
int test_move_declaration_heartbeat_restates_an_unchanged_destination(void);
int test_should_ai_throw_normal(void);
int test_should_ai_throw_replacer(void);
int test_should_ai_throw_baseman_to_own_cover(void);
int test_should_ai_drop_ball_scenario(void);
int test_determine_throw_target_base_advancing(void);
int test_determine_throw_target_base_retreating_and_pickoff(void);
int test_ai_throw_power_scales_with_distance(void);

// Pitching AI strategy (ai_pure/pitching_ai_strategy.c)
int test_decide_pitch_aim(void);

// Rules: outs (rules_pure/rules_outs.c — §33)
int test_forced_out_at_first_base(void);
int test_safe_on_first_base(void);
int test_runner_at_different_base(void);
int test_forced_out_at_second_base(void);
int test_free_walk_protection(void);
int test_out_of_bounds_protection(void);

// Rules: runs (rules_pure/rules_runs.c — §41/§42)
int test_is_regular_run(void);
int test_is_run_of_honor(void);
int test_is_displaced_run_of_honor_batter(void);

// Rules: strikes & §18(1) permanent runner (rules_pure/rules_strikes.c)
int test_determine_pitch_result_strike_and_ball_boundaries(void);
int test_batter_has_become_runner_permanently_threshold(void);
int test_contest_wrong_pitch_outcome_thresholds(void);

// Pure physics & geometry utilities (physics/ball_physics.c, core/field_layout.c, core/vector_math.c)
int test_ball_carries_as_far_as_a_real_one(void);
int test_ball_view_drawn_ball_stays_visible(void);
int test_bounce_keeps_the_measured_speed(void);
int test_ball_rolls_as_on_a_hockey_turf(void);
int test_ball_lands_exactly_where_it_touches(void);
int test_a_prediction_is_what_then_happens(void);
int test_throw_comes_to_the_hands(void);
int test_ball_race_distance_from_rest(void);
int test_ball_race_ranks_closer_fielder_sooner_and_skips_ineligible(void);
int test_ball_race_waits_for_high_fly_to_descend(void);
int test_field_init_positions_geometry(void);
int test_field_boundary_point_along_rays_and_clamping(void);
int test_vec3_distances_and_thresholds(void);
int test_vec3_setters_and_adders(void);

// Rules: the §12 side change (rules_pure/rules_side_change.c)
int test_designate_last_batter(void);
int test_is_last_batter_turn_reached(void);

// Rules: the §21 final resolution (rules_pure/rules_resolution.c)
int test_player_has_reached_final_resolution(void);

// Rules: §24 pitch rights (rules_pure/rules_pitch_rights.c)
int test_advance_pitch_rights_round_trip(void);
int test_pitch_rights_after_foul_reset(void);

// Rules: the quiet live-play beat during a pitch.
int test_rules_situation_pitch_hush(void);

// RNG stream splitting (core/rng.c)
int test_rng_split_parent_and_child_do_not_share_a_sequence(void);
int test_rng_split_siblings_are_independent(void);
int test_rng_split_child_stream_is_uniform(void);

// The swing minigame's geometry (actions_pure/swing_geometry.c)
int test_swing_loft_follows_the_declared_vertical(void);
int test_swing_geometry_stays_inside_its_acceptance_bands(void);
int test_swing_difficulty_rises_with_the_toss(void);

// Text layout, TrueType atlas, i18n, and headless UI bounds (core/text_layout.c, core/i18n.c)
int test_utf8_decoding_and_validation(void);
int test_font_atlas_loads_and_covers_nordic_glyphs(void);
int test_font_atlas_measure_and_chunked_quad_layout(void);
int test_text_layout_wrap_paragraphs_and_utf8_breaks(void);
int test_i18n_completeness_and_glyph_coverage(void);
int test_font_atlas_prefix_never_splits_a_character(void);
int test_ui_keyboard_types_names_like_a_physical_keyboard(void);

// 3D/2D matrix math, scene lighting, and aspect-ratio viewport (core/mat4.c, core/scene_light.c)
int test_mat4_trs_and_multiplication_order(void);
int test_mat4_projections_and_look_at(void);
int test_mat4_normal_matrix_handles_non_uniform_scale(void);
int test_scene_light_sun_dir_and_summer_evening(void);
int test_scene_light_eval_and_planar_shadow(void);

// Procedural stadium layout, clear-view guarantee, textures, meshes and the crowd (stadium/)
int test_stadium_clear_view_across_entire_field(void);
int test_stadium_seats_surround_the_sand(void);
int test_stadium_procedural_textures_and_scoreboard(void);
int test_stadium_meshes_and_crowd_vertices_integrity(void);

// Every camera outside play as a reel of shots (game/camera_reels.c)
int test_camera_reels_see_what_they_frame(void);
int test_camera_reels_drift_within_a_shot_and_cut_between(void);

// Keybinding configuration & labels (core/key_config.c)
int test_key_config_defaults_and_file_match(void);
int test_key_config_parse_overrides_and_fallbacks(void);
int test_key_config_labels_and_directions_format(void);
int test_key_config_rebind_swap_and_save_overlay_roundtrip(void);

// Minimal XML parser & roster/season persistence hardening (core/tiny_xml.c, fill_player_data.c, season.c)
int test_tiny_xml_parses_elements_attrs_entities_and_comments(void);
int test_tiny_xml_rejects_malformed_and_corrupt_inputs(void);
int test_season_save_load_and_catalog_xml_roundtrip(void);
int test_dynamic_team_catalog_user_overrides_and_fallbacks(void);
int test_profile_clubs_overrides_tombstones_and_export_roundtrip(void);

// Input edge detection, raw input, input profile, platform paths, kit atlas, and OBJ loader
int test_input_rapid_release_repress_clears_released(void);
int test_input_logical_composes_keyboard_and_virtual_sources(void);
int test_raw_input_utf8_text_editing_and_xml_filtering(void);
int test_a_key_a_field_took_stays_the_fields_until_it_lifts(void);
int test_input_profile_pads_and_localized_labels(void);
int test_gamepad_deadzone_snapping_and_multi_pad_compaction(void);
int test_gamepad_slots_survive_disconnect_and_reconnect(void);
int test_input_router_mixed_devices_kb_slot_and_edges(void);
int test_kit_atlas_parsing_clash_and_uv_islands(void);
int test_platform_save_path_bounds(void);
int test_platform_path_for_people_shortens_home(void);
int test_settings_and_profile_migration_idempotent(void);
int test_a_source_that_goes_away_releases_nothing(void);
int test_log_ring_and_diagnostics_report(void);
int test_load_obj_formats_and_error_paths(void);

// Normalized 2D pointer, scissor projection, and pure UI layout/scroll/tab widgets (core/pointer.c, ui/ui_layout.c)
int test_screen_design_frame_fills_every_surface(void);
int test_screen_readable_frame_keeps_a_unit_from_looking_small(void);
int test_screen_projection_is_composed_for_the_view(void);
int test_screen_point_and_scissor_roundtrip(void);
int test_pointer_tap_slop_never_under_a_finger(void);
int test_ui_metrics_floors_leave_the_desktop_and_lift_the_phone(void);
int test_pointer_latching_drag_slop_and_focus_reset(void);
int test_ui_button_scroll_list_and_tab_strip(void);
int test_ui_nav_and_spatial_focus(void);
int test_ui_screen_verbs_choose_step_lists_and_name_the_typist(void);
int test_ui_grid_folds_then_scrolls_and_walks_as_it_reads(void);
int test_ui_scaffold_gives_a_short_body_the_docks_row(void);
int test_ui_scaffold_keeps_still(void);
int test_ui_choice_row_and_scroll_focus(void);
int test_ui_table_columns(void);

// The crowd's rounds of applause and its hush (stadium/crowd.c).
int test_crowd_claps_a_round_for_each_ruling(void);
int test_crowd_never_stutters_into_a_second_round(void);
int test_crowd_applause_swells_and_fades_with_its_recording(void);
int test_crowd_celebrates_a_won_match_round_after_round(void);
int test_crowd_hushes_for_a_pitch(void);

// The ball's marks: a trail by the flight's kind, sand only on the field, a soft shadow only under a high batted ball.
int test_ball_view_marks_a_flight_by_its_kind(void);
int test_ball_view_trail_retracts_behind_a_caught_ball_and_a_reset_cuts(void);
int test_ball_view_throws_sand_only_where_the_ball_lands_on_the_field(void);
int test_ball_view_soft_shadow_lies_under_a_high_batted_ball_along_the_sun(void);
int test_body_skin_matches_blender_at_every_reference_frame(void);
int test_body_clip_sample_on_a_frame_is_that_frame_and_between_two_is_between(void);
int test_body_clip_a_loop_leads_from_its_last_frame_into_its_first(void);
int test_body_clip_a_single_motion_holds_its_ends(void);
int test_body_pose_blend_runs_from_one_pose_to_the_other_the_short_way(void);
int test_body_data_load_refuses_what_it_cannot_read(void);
int test_body_view_between_two_ticks_a_body_is_between_its_two_moments(void);
int test_body_view_a_change_of_clip_fades_from_where_the_body_was(void);
int test_body_view_a_fade_begun_inside_a_fade_starts_where_the_body_was(void);
int test_body_view_a_restart_fades_instead_of_sweeping_through_the_clip(void);
int test_body_view_a_loop_coming_round_its_end_moves_on(void);
int test_body_view_a_reset_cuts(void);
int test_body_view_a_windup_follows_the_engines_clock(void);
int test_body_view_a_winner_cheers_whenever_he_stands(void);
int test_body_view_a_batter_steps_as_he_walks_his_arc(void);
int test_body_view_an_ended_match_lets_a_fade_finish(void);
int test_body_view_a_body_carries_what_the_player_holds(void);
int test_body_view_stride_matches_distance_moved(void);

// test_touch_deck.c
int test_deck_offers_what_the_moment_allows(void);
int test_deck_controls_fit_a_finger_on_every_hand_held_screen(void);
int test_deck_a_finger_holds_what_it_pressed(void);
int test_deck_pad_points_at_bases_and_runs_eight_ways(void);
int test_deck_leaves_other_fingers_to_the_screen(void);
int test_hud_layout_keeps_every_figure_clear_on_every_screen(void);

#endif /* ALL_UNIT_H */
