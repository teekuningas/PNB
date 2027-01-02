#include "test_helpers.h"
#include <stdio.h>
#include "contracts/all_contracts.h"

#include <string.h>

int tests_run = 0;
int tests_failed = 0;

static void run_contract_tests(void)
{
    printf("Running Contract Tests (Stage Joinery, Gate Permissions, Lifecycles, Client & Menus)...\n");

    printf("\n--- 1. Lifecycles, Resets, Motion & Client Views ---\n");
    RUN_TEST(test_clear_frame_events_completeness);
    RUN_TEST(test_camera_eases_into_a_ball_that_teleports);
    RUN_TEST(test_camera_cuts_cleanly_on_a_reset);
    RUN_TEST(test_camera_keeps_up_with_a_ball_at_steady_speed);
    RUN_TEST(test_camera_holds_still_through_the_windup_and_a_feint);
    RUN_TEST(test_camera_tilts_rather_than_cranes_for_a_rising_pitch);
    RUN_TEST(test_camera_glides_seamlessly_across_a_walked_return);
    RUN_TEST(test_camera_walks_beside_the_ball_inside_the_field);
    RUN_TEST(test_camera_director_never_cuts_during_live_play_or_fouls);
    RUN_TEST(test_camera_director_side_change_and_match_end_choreography);
    RUN_TEST(test_soundscape_whistles_one_section_48_signal_a_tick);
    RUN_TEST(test_soundscape_play_effects_whistles_and_pause_muting);
    RUN_TEST(test_soundscape_crowd_applause_tiers_and_calm_stillness);
    RUN_TEST(test_soundscape_applause_reflects_turnout);
    RUN_TEST(test_player_view_preserves_phase_and_restart_boundaries);
    RUN_TEST(test_player_view_a_stride_keeps_its_step);
    RUN_TEST(test_player_view_clocks_every_clip_for_as_long_as_it_lasts);
    RUN_TEST(test_player_activity_facts_survive_same_tick_arrival);
    RUN_TEST(test_player_view_resets_before_batter_readiness);
    RUN_TEST(test_player_view_uses_wears_glove_across_all_24_players);
    RUN_TEST(test_player_view_pallopoika_throws_on_init_and_reset_and_stop_keeps_bare);
    RUN_TEST(test_player_facing_preserves_planar_displacement);
    RUN_TEST(test_a_stopped_player_stands_and_faces_the_ball);
    RUN_TEST(test_player_reset_recipes_rebuild_home_geometry);
    RUN_TEST(test_idle_fielder_returns_to_its_home_geometry);
    RUN_TEST(test_half_inning_replaces_batting_attributes_and_resources);
    RUN_TEST(test_foul_restores_presence_without_replacing_batting_resources);
    RUN_TEST(test_contest_pair_presence_has_its_own_lifetime);
    RUN_TEST(test_third_home_route_visits_flag_before_physical_arrival);
    RUN_TEST(test_third_home_retreat_returns_via_flag_to_third);
    RUN_TEST(test_runner_arrival_triggers_on_base_touch_before_stop_point);
    RUN_TEST(test_terminal_players_complete_all_exit_legs);
    RUN_TEST(test_simulate_raises_and_consumes_each_runner_arrival);
    RUN_TEST(test_batter_retreat_restores_at_bat_and_validator_rejects_on_base_at_home);
    RUN_TEST(test_a_fielder_walking_out_of_reach_still_catches_this_tick);
    RUN_TEST(test_a_fielder_walking_into_reach_catches_on_the_next_tick);

    printf("\n--- 2. Stage Joinery (Referee Reactions, Compound Resets, Flow Guards) ---\n");
    RUN_TEST(test_referee_starts_wounding_on_catch);
    RUN_TEST(test_referee_snapshots_on_pitch_released);

    // Foul detection contracts
    RUN_TEST(test_foul_detected_on_out_of_bounds_hit);
    RUN_TEST(test_foul_puts_a_runner_whose_base_is_taken_on_the_next);
    RUN_TEST(test_over_the_fence_fly_ball_calls_laiton_and_splashes_lake);
    RUN_TEST(test_foul_ball_splashes_only_at_visible_water);
    RUN_TEST(test_third_strike_over_fence_burns_and_bounced_hit_stays_inside);

    // Dead-ball return choreography & skip contracts
    RUN_TEST(test_foul_return_walked_and_skipped_reach_identical_world);
    RUN_TEST(test_side_change_return_walked_and_skipped_reach_identical_world);
    RUN_TEST(test_contest_pair_return_walked_and_skipped_reach_identical_world);
    RUN_TEST(test_return_gate_refuses_play_intents_and_skip_is_repeat_safe);
    RUN_TEST(test_human_action1_skips_active_return);
    RUN_TEST(test_return_targets_are_mutually_disjoint);
    RUN_TEST(test_every_player_owns_one_dugout_spot_inside_his_shelter);
    RUN_TEST(test_entrance_walked_and_skipped_reach_identical_world);
    RUN_TEST(test_match_end_gathers_the_winners_in_their_voittorinki);
    RUN_TEST(test_phase_end_walked_and_skipped_reach_identical_world);
    RUN_TEST(test_bench_jokers_rest_on_bench_and_walk_to_kaari_wings_on_side_change);
    RUN_TEST(test_side_change_bench_exchange_converges_equipment_and_pose_with_zero_pop);
    RUN_TEST(test_foul_return_watches_lake_ball_then_glides_camera_home);
    RUN_TEST(test_contest_pair_and_break_exit_converge_poses_and_drop_equipment);

    // End-of-inning run blocking contracts
    RUN_TEST(test_no_pending_runs_during_end_of_inning);
    RUN_TEST(test_no_free_walk_runs_during_end_of_inning);

    // Phase 6.5 Compound Resets
    RUN_TEST(test_compound_foul_and_end_of_inning);
    RUN_TEST(test_compound_hr_pair_and_uncatchable);
    RUN_TEST(test_contest_side_change_starts_from_the_first_pair);
    RUN_TEST(test_foul_blocks_safety_removal_and_contest_pair_end);
    RUN_TEST(test_contest_third_strike_foul_subsumes_foul_into_pair_end);
    RUN_TEST(test_contest_last_pair_third_strike_foul_upgrades_to_inning_end);
    RUN_TEST(test_contest_pair_end_blocks_post_play_runs);
    RUN_TEST(test_contest_batter_out_leaves_live_runner);

    // Event→Decision promotion contracts
    RUN_TEST(test_bat_outcome_promotion);

    // Action state auto-clear contracts (Bug #8 regression)

    // Run-scoring guard contracts (Bug #9 regression)
    RUN_TEST(test_wounded_runner_cannot_score_run);

    // Catching-AI intent contracts (the drop migration)
    RUN_TEST(test_reset_clears_declared_intent);

    printf("\n--- 3. INGEST Gate Permissions & Action Actualization Lifecycles ---\n");
    RUN_TEST(test_control_stage_precedes_execution);

    // Pitch contracts (a declared power and aim → the engine-owned windup)
    RUN_TEST(test_pitch_aimed_releases_with_declared_velocity);
    RUN_TEST(test_swing_declared_values_drive_the_contact);
    RUN_TEST(test_swing_declarations_are_repeat_safe);
    RUN_TEST(test_a_swing_never_declared_is_not_a_miss);
    RUN_TEST(test_a_withdrawn_swing_does_not_reach_the_ball);
    RUN_TEST(test_a_swing_declared_with_no_pitch_is_refused);
    RUN_TEST(test_swing_aim_launches_at_the_angle_walked);
    RUN_TEST(test_batting_motion_and_recovery_follow_physical_time);
    RUN_TEST(test_drop_refused_during_a_later_windup);
    RUN_TEST(test_controlled_fielder_holds_during_a_later_windup);
    RUN_TEST(test_pitch_unaimed_releases_leftmost_toward_batter);
    RUN_TEST(test_pitch_aim_declared_during_the_windup_is_the_aim_released);
    RUN_TEST(test_no_pitch_after_three_correct_pitches);

    // The gate owns the pitch's and the throw's permissions
    RUN_TEST(test_pitch_permission_names_each_rule);
    RUN_TEST(test_a_refused_pitch_begins_nothing);
    RUN_TEST(test_throw_permission_names_each_rule);
    RUN_TEST(test_contributions_need_an_action_to_contribute_to);
    RUN_TEST(test_one_catching_action_per_tick_whatever_the_order);
    RUN_TEST(test_pitch_and_throw_values_are_repeat_safe);
    RUN_TEST(test_a_late_beginning_changes_nothing);

    // A base-run command is for the runner holding the base at the top of the tick
    RUN_TEST(test_a_base_run_needs_a_runner);
    RUN_TEST(test_a_base_run_for_no_base_is_malformed);
    RUN_TEST(test_batter_cannot_commit_before_first_pitch_but_may_arm);
    RUN_TEST(test_batter_commit_on_pitch_release_tick_is_refused_at_frame_top);
    RUN_TEST(test_an_order_given_in_the_flight_lapses_with_the_pitch);
    RUN_TEST(test_batter_leave_home_lifecycle_through_referee);
    RUN_TEST(test_runner_order_and_lead_are_repeat_safe_and_gated);
    RUN_TEST(test_delay_of_game_heittely_warns_then_awards_free_walk);
    RUN_TEST(test_delay_of_game_heittely_resets_and_exemptions);
    RUN_TEST(test_runner_instinct_baseline_lead_and_physical_throw_retreat);
    RUN_TEST(test_runner_instinct_retreats_from_charging_ball_carrier);
    RUN_TEST(test_runner_instinct_uncommitted_retreat_on_batted_ball);

    // Throw contracts (a declared target and power → the engine windup clock)
    RUN_TEST(test_throw_declared_whole_releases_sized_to_power);
    RUN_TEST(test_throw_target_then_power_engine_times_release);
    RUN_TEST(test_throw_recovery_preserves_the_movement_boundary);
    RUN_TEST(test_throw_recovery_is_independent_of_animation);
    RUN_TEST(test_ai_baseman_throws_to_idle_cover_on_own_base);
    RUN_TEST(test_throw_launch_speed_scales_with_thrower_power);
    RUN_TEST(test_throw_can_reaim_while_unpowered_and_is_repeat_safe);

    printf("\n--- Fielder movement (the destination message and the engine mover) ---\n");
    RUN_TEST(test_a_throw_nobody_waits_for_is_a_loose_ball);
    RUN_TEST(test_first_base_throw_from_home_and_pitch_rights_base_cover);
    RUN_TEST(test_the_race_foretells_the_catch);
    RUN_TEST(test_a_runner_goes_when_he_is_there_before_the_ball);
    RUN_TEST(test_a_koppi_keeps_runners_on_and_calls_them_back);
    RUN_TEST(test_runners_are_weighed_together);
    RUN_TEST(test_position_burn_doomed_runner_after_koppi);
    RUN_TEST(test_position_do_not_throw_to_empty_base);
    RUN_TEST(test_position_two_outs_burns_fastest_third_out_to_stop_run);
    RUN_TEST(test_position_pickoff_leading_runner_and_pitch_timing_law);
    RUN_TEST(test_position_captain_shifts_against_hit_habit);
    RUN_TEST(test_position_throw_ahead_of_forward_runner);
    RUN_TEST(test_catching_ai_throw_delay_pauses_before_throwing);
    RUN_TEST(test_runner_ticks_agree_with_section_14_touch_arrival);
    RUN_TEST(test_position_batting_ai_reacts_to_between_pitch_pickoff);
    RUN_TEST(test_position_close_pesakilpa_throw_margin_and_pickoff_envelope);
    RUN_TEST(test_position_batting_ai_reads_pitch_post_apex_and_adapts_pitch_memory);
    RUN_TEST(test_position_pitching_captain_three_rules_and_leave_memory);
    RUN_TEST(test_move_target_sets_velocity_toward_the_point);
    RUN_TEST(test_move_target_at_the_fielder_is_a_no_op);
    RUN_TEST(test_move_target_stops_on_arrival);
    RUN_TEST(test_duplicate_messages_in_one_frame_equal_one);
    RUN_TEST(test_move_target_refused_without_a_controlled_fielder);
    RUN_TEST(test_reset_recipes_leave_no_throw_recovery);
    RUN_TEST(test_fielder_run_speed_scales_with_attributes);
    RUN_TEST(test_seat_refuses_regular_when_order_spent);
    RUN_TEST(test_seat_refuses_a_spent_joker);
    RUN_TEST(test_seat_refuses_a_regular_out_of_turn);
    RUN_TEST(test_seat_waits_for_home_then_seats_the_named_joker);
    RUN_TEST(test_repeated_seat_requests_seat_once);
    RUN_TEST(test_seat_refuses_when_no_decision_is_open);
    RUN_TEST(test_declared_aim_walks_the_batter_and_arrives_exactly);
    RUN_TEST(test_aim_beyond_the_arc_stands_at_its_end);
    RUN_TEST(test_restating_the_aim_changes_nothing);
    RUN_TEST(test_silence_leaves_the_aim_alone);
    RUN_TEST(test_seat_naming_a_non_player_is_malformed);

    printf("\n--- Koppi catch guard & lukkari evasion (§30 / §25) ---\n");
    RUN_TEST(test_batted_ball_clears_released_by_and_arms_the_reaction);
    RUN_TEST(test_reaction_blocks_immediate_clip_then_allows_lukkari_and_close_infield_catch);
    RUN_TEST(test_fielders_read_a_hit_and_then_run_after_it);
    RUN_TEST(test_nobody_stirs_while_the_pitch_is_up);
    RUN_TEST(test_bounced_throw_never_unwounds_koppi_while_tactical_drop_within_half_second_does);

    printf("\n--- §24 pitch rights & AI throw-permission guard ---\n");
    RUN_TEST(test_pitch_rights_gate_refuses_without_rights);
    RUN_TEST(test_referee_pitch_rights_lifecycle);
    RUN_TEST(test_ai_walks_the_ball_in_from_beside_the_base);
    RUN_TEST(test_ai_targets_an_advance_but_not_a_retreat);

    printf("\n--- §20 / §42 overtaking & §36 tuplahaava edge cases ---\n");
    RUN_TEST(test_overtaking_cross_base_same_frame_avoids_false_tuplahaava);
    RUN_TEST(test_overtaking_same_frame_tie_resolves_deterministically);
    RUN_TEST(test_displaced_run_of_honor_not_burnt_when_ball_at_home_same_tick);
    RUN_TEST(test_tactical_drop_after_tuplahaava_arrival_displaces_prior_occupant);
    RUN_TEST(test_wound_pending_finalizes_after_multi_base_advance);
    RUN_TEST(test_retreating_runner_who_loses_safety_on_field_base_is_redirected_forward);
    RUN_TEST(test_displaced_pending_run_of_honor_foul_and_koppi_void_cleanly);
    RUN_TEST(test_contest_extra_rounds_batting_parity);
    RUN_TEST(test_contest_first_wrong_pitch_never_offers_free_walk);
    RUN_TEST(test_contest_second_wrong_pitch_offers_walk_and_accept_ends_pair);
    RUN_TEST(test_contest_second_wrong_pitch_decline_preserves_balls_and_pair);
    RUN_TEST(test_contest_third_wrong_pitch_awards_two_runs_directly_no_offer);
    RUN_TEST(test_contest_wrong_pitch_walkoff_and_last_pair_upgrades);
    RUN_TEST(test_contest_pair_end_finishes_swing_animation_without_allowing_new_pitch);
    RUN_TEST(test_wounded_runner_not_overwritten_by_same_frame_force_out);
    RUN_TEST(test_foul_grace_blocks_safety_and_last_batter_inning_end);
    RUN_TEST(test_run_of_honor_requires_batted_hit_and_retires_in_contest);
    RUN_TEST(test_koppi_wounds_strike_three_batter_still_at_home_and_tuplahaava_cases);
    RUN_TEST(test_strike_three_strips_home_safety_blocks_retreat_and_allows_first_base_burn);
    RUN_TEST(test_wound_pending_retreating_batter_is_redirected_forward);
    RUN_TEST(test_regular_order_advances_on_turn_conclusion_not_entry);
    RUN_TEST(test_third_out_preserves_unresolved_regular_but_advances_on_simultaneous_conclusion);
    RUN_TEST(test_early_foul_reset_restores_batter_order_index_after_premature_first_arrival);

    printf("\n--- Engine, Referee, AI, Reset & Screen Hardening ---\n");
    RUN_TEST(test_the_nearest_fielder_takes_the_ball);
    RUN_TEST(test_run_back_preserves_advancing_freely);
    RUN_TEST(test_lead_from_first_and_second_clears_the_base_arc);
    RUN_TEST(test_invalid_intent_kind_on_catching_channel_is_malformed);
    RUN_TEST(test_catching_ai_handles_missing_pitcher_and_resets_timer_on_pickoff);
    RUN_TEST(test_ai_minds_are_isolated_per_team);
    RUN_TEST(test_leave_ball_lets_foul_drop_and_wakes_on_fair_bounce);
    RUN_TEST(test_one_man_fetches_the_ball_and_another_takes_his_base);
    RUN_TEST(test_a_base_is_covered_exactly_where_it_is_not_held);
    RUN_TEST(test_an_order_replaces_the_instinct_while_it_is_given);
    RUN_TEST(test_the_ball_is_handed_to_a_lukkari_within_arms_reach);
    RUN_TEST(test_formation_intent_is_repeat_safe_and_refused_during_pitch);
    RUN_TEST(test_men_hold_posts_before_pitch_and_cover_open_bases_on_hit);
    RUN_TEST(test_normal_play_free_walk_offer_closes_on_end_of_inning);
    RUN_TEST(test_pending_run_not_double_counted_on_same_tick_other_arrival);
    RUN_TEST(test_immediate_run_after_non_fly_catch_without_ground_bounce);
    RUN_TEST(test_free_walk_resolution_guards_status_scoring_and_ahead_safety);
    RUN_TEST(test_tuplahaava_third_base_runner_out_when_ball_at_home);
    RUN_TEST(test_game_setup_clamps_homerun_pairs_and_clears_trailing_slots);
    RUN_TEST(test_foul_reset_syncs_restored_runner_previous_location);
    RUN_TEST(test_game_screen_entry_resets_client_input_hud_and_snaps_camera);
    RUN_TEST(test_hud_refusal_hints_and_offer_pointer_buttons);
    RUN_TEST(test_hud_pitch_hint_retires_when_throw_takes_over);
    RUN_TEST(test_pitch_refused_during_foul_and_end_of_inning_grace_windows);
    RUN_TEST(test_gate_refusals_surface_through_tick_outputs);
    RUN_TEST(test_tactical_drop_unwound_resolves_two_wound_marked_runners_cleanly);
    RUN_TEST(test_a_koppi_that_wounds_nobody_is_still_whistled);

    printf("\n--- 4. State Validator Liveness & Menu State Machines ---\n");
    RUN_TEST(test_state_validator_rejects_every_resting_invariant_violation);
    RUN_TEST(test_period_summary_menu_transitions);
    // The menu screens, one at a time (test_menu_screens.c)
    RUN_TEST(test_front_menu_navigation_and_language_toggle);
    RUN_TEST(test_front_menu_lays_out_for_the_screen);
    RUN_TEST(test_matchup_lays_out_for_every_screen);
    RUN_TEST(test_line_ups_lay_out_for_every_screen);
    RUN_TEST(test_side_select_and_hutunkeitto_lay_out_for_every_screen);
    RUN_TEST(test_help_and_season_doors_lay_out_for_every_screen);
    RUN_TEST(test_season_setup_lays_out_for_every_screen);
    RUN_TEST(test_season_load_and_champions_lay_out_for_every_screen);
    RUN_TEST(test_season_hub_lays_out_for_every_screen);
    RUN_TEST(test_season_schedule_pages_every_day_with_the_players_match_in_view);
    RUN_TEST(test_app_the_escape_that_cancels_a_binding_stays_in_controls);
    RUN_TEST(test_app_the_enter_that_names_a_club_closes_its_keyboard);
    RUN_TEST(test_app_the_result_card_stays_put_as_its_walk_ends);
    RUN_TEST(test_app_a_broken_state_is_reported_once_and_play_goes_on);
    RUN_TEST(test_controls_lays_out_for_every_screen);
    RUN_TEST(test_clubs_and_keyboard_lay_out_for_every_screen);
    RUN_TEST(test_cards_over_the_field_leave_the_way_on_its_corner);
    RUN_TEST(test_a_result_card_reads_every_phase_whole);
    RUN_TEST(test_every_referee_word_is_read_whole);
    RUN_TEST(test_the_hud_names_the_batter_until_he_is_a_runner);
    RUN_TEST(test_matchup_lists_choose_their_clubs_and_walk_on_to_side_select);
    RUN_TEST(test_side_select_seats_each_device_and_routes_the_match);
    RUN_TEST(test_side_select_on_a_phone_and_with_a_gamepad_plugged_in_and_out);
    RUN_TEST(test_batting_order_marks_swaps_and_steps_back_one_layer_at_a_time);
    RUN_TEST(test_contest_line_up_opens_suggested_and_changes_by_toggling);
    RUN_TEST(test_hutunkeitto_menu_1p_2p_grip_freeze_and_choice);
    RUN_TEST(test_pause_overlay_navigation_and_safe_escape);
    RUN_TEST(test_game_over_headline_normal_and_mirror);
    RUN_TEST(test_help_reads_on_from_next_and_turns_pages_by_tabs);
    RUN_TEST(test_season_pages_open_from_their_choices_and_step_back_to_their_parents);
    RUN_TEST(test_regular_season_picks_twelve_only_when_the_catalog_is_larger);
    RUN_TEST(test_season_schedule_choices_follow_visual_order);
    RUN_TEST(test_season_champions_are_enshrined_once_and_shown);
    RUN_TEST(test_controls_menu_rebinding_conflict_swap_and_reset);
    RUN_TEST(test_clubs_editor_rename_kit_roster_clone_delete_reset);
    RUN_TEST(test_clubs_names_type_by_touch_and_gamepad_on_the_on_screen_keyboard);
    RUN_TEST(test_menus_pointer_click_hover_scroll_and_pause_overlay);
    RUN_TEST(test_every_screen_speaks_one_grammar);
    RUN_TEST(test_every_pointer_control_is_reachable_with_arrows);
    // The router and the match setup flows (test_menu_flows.c)
    RUN_TEST(test_every_match_setup_flow_walks_its_table_forward_and_back);
    RUN_TEST(test_line_ups_keep_their_edits_across_back_and_forward);
    RUN_TEST(test_between_periods_line_ups_open_as_the_last_period_left_them);
    RUN_TEST(test_super_inning_side_is_chosen_by_the_opening_hutunkeitto_winner);
    RUN_TEST(test_game_over_resets_menu_mode_for_second_match_and_season);
    RUN_TEST(test_standalone_homerun_contest_full_menu_and_match_flow);
    RUN_TEST(test_back_button_is_shown_exactly_where_back_leads_and_leaves_the_screen);
    RUN_TEST(test_app_get_ui_context_covers_all_phases);
    RUN_TEST(test_multi_controller_routing_kb_gamepad_and_pointer_together);
    RUN_TEST(test_hud_stacks_simultaneous_referee_verdicts);
    RUN_TEST(test_app_suspends_and_resumes_a_paused_match);
    RUN_TEST(test_app_resumes_a_season_fixture_and_returns_to_season_hub);
    RUN_TEST(test_app_resumes_a_period_break_without_replaying_period_one);
}

int main(int argc, char* argv[])
{
    printf("========================================\n");
    printf("PNB Contract Test Suite\n");
    printf("========================================\n\n");

    run_contract_tests();

    printf("\n========================================\n");
    printf("Tests run: %d\n", tests_run);
    printf("Tests failed: %d\n", tests_failed);
    printf("========================================\n");

    return tests_failed;
}
