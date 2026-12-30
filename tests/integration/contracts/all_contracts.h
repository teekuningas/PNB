#ifndef ALL_CONTRACTS_H
#define ALL_CONTRACTS_H

// Lifecycle contract tests
int test_clear_frame_events_completeness(void);
int test_camera_eases_into_a_ball_that_teleports(void);
int test_camera_cuts_cleanly_on_a_reset(void);
int test_camera_keeps_up_with_a_ball_at_steady_speed(void);
int test_camera_holds_still_through_the_windup_and_a_feint(void);
int test_camera_tilts_rather_than_cranes_for_a_rising_pitch(void);
int test_camera_glides_seamlessly_across_a_walked_return(void);
int test_camera_walks_beside_the_ball_inside_the_field(void);
int test_camera_director_never_cuts_during_live_play_or_fouls(void);
int test_camera_director_side_change_and_match_end_choreography(void);
int test_soundscape_whistles_one_section_48_signal_a_tick(void);
int test_soundscape_play_effects_whistles_and_pause_muting(void);
int test_soundscape_crowd_applause_tiers_and_calm_stillness(void);
int test_soundscape_applause_reflects_turnout(void);
int test_player_view_preserves_phase_and_restart_boundaries(void);
int test_player_view_a_stride_keeps_its_step(void);
int test_player_view_clocks_every_clip_for_as_long_as_it_lasts(void);
int test_player_activity_facts_survive_same_tick_arrival(void);
int test_player_view_resets_before_batter_readiness(void);
int test_player_view_uses_wears_glove_across_all_24_players(void);
int test_player_view_pallopoika_throws_on_init_and_reset_and_stop_keeps_bare(void);
int test_player_facing_preserves_planar_displacement(void);
int test_a_stopped_player_stands_and_faces_the_ball(void);
int test_player_reset_recipes_rebuild_home_geometry(void);
int test_idle_fielder_returns_to_its_home_geometry(void);
int test_half_inning_replaces_batting_attributes_and_resources(void);
int test_foul_restores_presence_without_replacing_batting_resources(void);
int test_contest_pair_presence_has_its_own_lifetime(void);
int test_third_home_route_visits_flag_before_physical_arrival(void);
int test_third_home_retreat_returns_via_flag_to_third(void);
int test_terminal_players_complete_all_exit_legs(void);
int test_simulate_raises_and_consumes_each_runner_arrival(void);
int test_batter_retreat_restores_at_bat_and_validator_rejects_on_base_at_home(void);
// SIMULATE asks the catch against the fielders where the previous tick left them
int test_a_fielder_walking_out_of_reach_still_catches_this_tick(void);
int test_a_fielder_walking_into_reach_catches_on_the_next_tick(void);

// Referee reaction contract tests
int test_referee_starts_wounding_on_catch(void);
int test_referee_snapshots_on_pitch_released(void);

// Foul detection contract tests
int test_foul_detected_on_out_of_bounds_hit(void);
int test_foul_puts_a_runner_whose_base_is_taken_on_the_next(void);
int test_over_the_fence_fly_ball_calls_laiton_and_splashes_lake(void);
int test_foul_ball_splashes_only_at_visible_water(void);
int test_third_strike_over_fence_burns_and_bounced_hit_stays_inside(void);

// Dead-ball return choreography & skip contracts
int test_foul_return_walked_and_skipped_reach_identical_world(void);
int test_side_change_return_walked_and_skipped_reach_identical_world(void);
int test_contest_pair_return_walked_and_skipped_reach_identical_world(void);
int test_return_gate_refuses_play_intents_and_skip_is_repeat_safe(void);
int test_human_action1_skips_active_return(void);
int test_return_targets_are_mutually_disjoint(void);
int test_every_player_owns_one_dugout_spot_inside_his_shelter(void);
int test_entrance_walked_and_skipped_reach_identical_world(void);
int test_match_end_gathers_the_winners_in_their_voittorinki(void);
int test_phase_end_walked_and_skipped_reach_identical_world(void);
int test_bench_jokers_rest_on_bench_and_walk_to_kaari_wings_on_side_change(void);
int test_side_change_bench_exchange_converges_equipment_and_pose_with_zero_pop(void);
int test_foul_return_watches_lake_ball_then_glides_camera_home(void);
int test_contest_pair_and_break_exit_converge_poses_and_drop_equipment(void);

// End-of-inning run blocking contract tests
int test_no_pending_runs_during_end_of_inning(void);
int test_no_free_walk_runs_during_end_of_inning(void);

// Phase 6.5
int test_compound_foul_and_end_of_inning(void);
int test_compound_hr_pair_and_uncatchable(void);
int test_contest_side_change_starts_from_the_first_pair(void);
int test_foul_blocks_safety_removal_and_contest_pair_end(void);
int test_contest_third_strike_foul_subsumes_foul_into_pair_end(void);
int test_contest_last_pair_third_strike_foul_upgrades_to_inning_end(void);
int test_contest_pair_end_blocks_post_play_runs(void);
int test_contest_batter_out_leaves_live_runner(void);

// Event→Decision promotion contracts
int test_bat_outcome_promotion(void);

// Run-scoring guard contracts (a wounded runner must not be awarded a run)
int test_wounded_runner_cannot_score_run(void);

// Reset-recipe contracts (nothing a producer declared survives a reset)
int test_reset_clears_declared_intent(void);

// Catching-AI intent contracts (the drop migration)

// Pipeline ordering contracts (the control-stage slice — CONTROL at the frame top)
int test_control_stage_precedes_execution(void);

// Pitch contracts (a declared power and aim → the engine-owned windup)
int test_pitch_aimed_releases_with_declared_velocity(void);
int test_pitch_unaimed_is_valesyotto(void);
int test_pitch_aim_declared_during_the_windup_is_the_aim_released(void);
int test_no_pitch_after_three_correct_pitches(void);

// The gate owns the pitch's and the throw's permissions
int test_pitch_permission_names_each_rule(void);
int test_a_refused_pitch_begins_nothing(void);
int test_throw_permission_names_each_rule(void);
int test_contributions_need_an_action_to_contribute_to(void);
int test_one_catching_action_per_tick_whatever_the_order(void);
int test_pitch_and_throw_values_are_repeat_safe(void);
int test_a_late_beginning_changes_nothing(void);

// A base-run command is for the runner holding the base at the top of the tick
int test_a_base_run_needs_a_runner(void);
int test_a_base_run_for_no_base_is_malformed(void);
int test_batter_cannot_commit_before_first_pitch_but_may_arm(void);
int test_batter_commit_on_pitch_release_tick_is_refused_at_frame_top(void);
int test_an_order_given_in_the_flight_lapses_with_the_pitch(void);
int test_batter_leave_home_lifecycle_through_referee(void);

// Throw contracts (a declared target and power → the engine windup clock)
int test_throw_declared_whole_releases_sized_to_power(void);
int test_throw_target_then_power_engine_times_release(void);
int test_throw_recovery_preserves_the_movement_boundary(void);
int test_throw_recovery_is_independent_of_animation(void);
int test_ai_baseman_throws_to_idle_cover_on_own_base(void);
int test_throw_launch_speed_scales_with_thrower_power(void);

// Fielder-movement contracts (the destination message and the engine mover)
int test_a_throw_nobody_waits_for_is_a_loose_ball(void);
int test_the_race_foretells_the_catch(void);
int test_a_runner_goes_when_he_is_there_before_the_ball(void);
int test_a_koppi_keeps_runners_on_and_calls_them_back(void);
int test_runners_are_weighed_together(void);
int test_move_target_sets_velocity_toward_the_point(void);
int test_move_target_at_the_fielder_is_a_no_op(void);
int test_move_target_stops_on_arrival(void);
int test_duplicate_messages_in_one_frame_equal_one(void);
int test_move_target_refused_without_a_controlled_fielder(void);
int test_reset_recipes_leave_no_throw_recovery(void);
int test_fielder_run_speed_scales_with_attributes(void);
int test_formation_intent_is_repeat_safe_and_refused_during_pitch(void);
int test_men_hold_posts_before_pitch_and_cover_open_bases_on_hit(void);

// §12 batter-offer contract — only a joker may be seated once the order has come round
// §27/§12/§7 — who may take the bat, refused at the INGEST gate (tests/.../test_batter_selection.c)
int test_seat_refuses_regular_when_order_spent(void);
int test_seat_refuses_a_spent_joker(void);
int test_seat_refuses_a_regular_out_of_turn(void);
int test_seat_waits_for_home_then_seats_the_named_joker(void);
int test_repeated_seat_requests_seat_once(void);
int test_seat_refuses_when_no_decision_is_open(void);
int test_declared_aim_walks_the_batter_and_arrives_exactly(void);
int test_aim_beyond_the_arc_stands_at_its_end(void);
int test_restating_the_aim_changes_nothing(void);
int test_silence_leaves_the_aim_alone(void);
int test_seat_naming_a_non_player_is_malformed(void);

// The swing slice — declared values, repeat-safety, silence, withdrawal, and the gate's refusal.
int test_swing_declared_values_drive_the_contact(void);
int test_swing_declarations_are_repeat_safe(void);
int test_a_swing_never_declared_is_not_a_miss(void);
int test_a_withdrawn_swing_does_not_reach_the_ball(void);
int test_a_swing_declared_with_no_pitch_is_refused(void);
int test_swing_aim_launches_at_the_angle_walked(void);
int test_batting_motion_and_recovery_follow_physical_time(void);

// A pitch is in progress for its whole windup, on every pitch of a half-inning, not only the first.
int test_drop_refused_during_a_later_windup(void);
int test_controlled_fielder_holds_during_a_later_windup(void);

// §30 / §25 koppi catch guard, reaction_ticks, and lukkari evasion
int test_batted_ball_clears_released_by_and_arms_the_reaction(void);
int test_reaction_blocks_immediate_clip_then_allows_lukkari_and_close_infield_catch(void);
int test_fielders_read_a_hit_and_then_run_after_it(void);
int test_nobody_stirs_while_the_pitch_is_up(void);
int test_bounced_throw_never_unwounds_koppi_while_tactical_drop_within_half_second_does(void);

// §24 pitch rights & AI throw-permission guard
int test_pitch_rights_gate_refuses_without_rights(void);
int test_referee_pitch_rights_lifecycle(void);
int test_ai_walks_the_ball_in_from_beside_the_base(void);
int test_ai_targets_an_advance_but_not_a_retreat(void);

// §20 / §42 overtaking, same-frame arrival ordering, and §36 tuplahaava edge cases
int test_overtaking_cross_base_same_frame_avoids_false_tuplahaava(void);
int test_overtaking_same_frame_tie_resolves_deterministically(void);
int test_displaced_run_of_honor_not_burnt_when_ball_at_home_same_tick(void);
int test_tactical_drop_after_tuplahaava_arrival_displaces_prior_occupant(void);
int test_wound_pending_finalizes_after_multi_base_advance(void);
int test_retreating_runner_who_loses_safety_on_field_base_is_redirected_forward(void);
int test_displaced_pending_run_of_honor_foul_and_koppi_void_cleanly(void);

// §8 Home-run contest wrong-pitch rules (2 wrong -> optional free walk; 3 wrong -> immediate 2 runs)
int test_contest_extra_rounds_batting_parity(void);
int test_contest_first_wrong_pitch_never_offers_free_walk(void);
int test_contest_second_wrong_pitch_offers_walk_and_accept_ends_pair(void);
int test_contest_second_wrong_pitch_decline_preserves_balls_and_pair(void);
int test_contest_third_wrong_pitch_awards_two_runs_directly_no_offer(void);
int test_contest_wrong_pitch_walkoff_and_last_pair_upgrades(void);
int test_contest_pair_end_finishes_swing_animation_without_allowing_new_pitch(void);

// §33/§36, §12/§35, and §42/§8 audit bugfix contracts
int test_wounded_runner_not_overwritten_by_same_frame_force_out(void);
int test_foul_grace_blocks_safety_and_last_batter_inning_end(void);
int test_run_of_honor_requires_batted_hit_and_retires_in_contest(void);
int test_strike_three_strips_home_safety_blocks_retreat_and_allows_first_base_burn(void);
int test_wound_pending_retreating_batter_is_redirected_forward(void);
int test_regular_order_advances_on_turn_conclusion_not_entry(void);
int test_third_out_preserves_unresolved_regular_but_advances_on_simultaneous_conclusion(void);
int test_early_foul_reset_restores_batter_order_index_after_premature_first_arrival(void);

// Engine, referee, AI, setup, reset & screen hardening contracts
int test_the_nearest_fielder_takes_the_ball(void);
int test_run_back_preserves_advancing_freely(void);
int test_lead_from_first_and_second_clears_the_base_arc(void);
int test_invalid_intent_kind_on_catching_channel_is_malformed(void);
int test_catching_ai_handles_missing_pitcher_and_resets_timer_on_pickoff(void);
int test_ai_minds_are_isolated_per_team(void);
int test_taking_a_fielder_over_is_repeat_safe_and_stops_nobody(void);
int test_one_man_fetches_the_ball_and_another_takes_his_base(void);
int test_a_base_is_covered_exactly_where_it_is_not_held(void);
int test_an_order_replaces_the_instinct_while_it_is_given(void);
int test_the_ball_is_handed_to_a_lukkari_within_arms_reach(void);
int test_normal_play_free_walk_offer_closes_on_end_of_inning(void);
int test_pending_run_not_double_counted_on_same_tick_other_arrival(void);
int test_immediate_run_after_non_fly_catch_without_ground_bounce(void);
int test_free_walk_resolution_guards_status_scoring_and_ahead_safety(void);
int test_tuplahaava_third_base_runner_out_when_ball_at_home(void);
int test_game_setup_clamps_homerun_pairs_and_clears_trailing_slots(void);
int test_foul_reset_syncs_restored_runner_previous_location(void);
int test_game_screen_entry_resets_client_input_hud_and_snaps_camera(void);
int test_hud_refusal_hints_and_offer_pointer_buttons(void);
int test_hud_pitch_hint_retires_when_throw_takes_over(void);
int test_pitch_refused_during_foul_and_end_of_inning_grace_windows(void);
int test_gate_refusals_surface_through_tick_outputs(void);
int test_tactical_drop_unwound_resolves_two_wound_marked_runners_cleanly(void);
int test_a_koppi_that_wounds_nobody_is_still_whistled(void);

// Client/App: menu state-machine transitions & state-validator liveness
int test_period_summary_menu_transitions(void);
// The menu screens, one at a time (test_menu_screens.c)
int test_front_menu_navigation_and_language_toggle(void);
int test_front_menu_lays_out_for_the_screen(void);
int test_matchup_lays_out_for_every_screen(void);
int test_line_ups_lay_out_for_every_screen(void);
int test_side_select_and_hutunkeitto_lay_out_for_every_screen(void);
int test_help_and_season_doors_lay_out_for_every_screen(void);
int test_season_setup_lays_out_for_every_screen(void);
int test_season_load_and_champions_lay_out_for_every_screen(void);
int test_season_hub_lays_out_for_every_screen(void);
int test_season_schedule_pages_every_day_with_the_players_match_in_view(void);
int test_app_the_escape_that_cancels_a_binding_stays_in_controls(void);
int test_app_the_enter_that_names_a_club_closes_its_keyboard(void);
int test_app_the_result_card_stays_put_as_its_walk_ends(void);
int test_app_a_broken_state_is_reported_once_and_play_goes_on(void);
int test_controls_lays_out_for_every_screen(void);
int test_clubs_and_keyboard_lay_out_for_every_screen(void);
int test_cards_over_the_field_leave_the_way_on_its_corner(void);
int test_a_result_card_reads_every_phase_whole(void);
int test_every_referee_word_is_read_whole(void);
int test_the_hud_names_the_batter_until_he_is_a_runner(void);
int test_matchup_lists_choose_their_clubs_and_walk_on_to_side_select(void);
int test_side_select_seats_each_device_and_routes_the_match(void);
int test_side_select_on_a_phone_and_with_a_gamepad_plugged_in_and_out(void);
int test_batting_order_marks_swaps_and_steps_back_one_layer_at_a_time(void);
int test_contest_line_up_opens_suggested_and_changes_by_toggling(void);
int test_hutunkeitto_menu_1p_2p_grip_freeze_and_choice(void);
int test_pause_overlay_navigation_and_safe_escape(void);
int test_game_over_headline_normal_and_mirror(void);
int test_help_reads_on_from_next_and_turns_pages_by_tabs(void);
int test_season_pages_open_from_their_choices_and_step_back_to_their_parents(void);
int test_regular_season_picks_twelve_only_when_the_catalog_is_larger(void);
int test_season_schedule_choices_follow_visual_order(void);
int test_season_champions_are_enshrined_once_and_shown(void);
int test_controls_menu_rebinding_conflict_swap_and_reset(void);
int test_clubs_editor_rename_kit_roster_clone_delete_reset(void);
int test_clubs_names_type_by_touch_and_gamepad_on_the_on_screen_keyboard(void);
int test_menus_pointer_click_hover_scroll_and_pause_overlay(void);
int test_every_screen_speaks_one_grammar(void);
int test_every_pointer_control_is_reachable_with_arrows(void);
// The router and the match setup flows (test_menu_flows.c)
int test_every_match_setup_flow_walks_its_table_forward_and_back(void);
int test_line_ups_keep_their_edits_across_back_and_forward(void);
int test_between_periods_line_ups_open_as_the_last_period_left_them(void);
int test_super_inning_side_is_chosen_by_the_opening_hutunkeitto_winner(void);
int test_game_over_resets_menu_mode_for_second_match_and_season(void);
int test_standalone_homerun_contest_full_menu_and_match_flow(void);
int test_back_button_is_shown_exactly_where_back_leads_and_leaves_the_screen(void);
int test_app_get_ui_context_covers_all_phases(void);
int test_multi_controller_routing_kb_gamepad_and_pointer_together(void);
int test_state_validator_rejects_every_resting_invariant_violation(void);

#endif // ALL_CONTRACTS_H
