#ifndef ALL_SCRIPTED_H
#define ALL_SCRIPTED_H

// Headless scripted-human tests (the "scripted" tier — the second of the three headless drivers).
int test_scripted_human_runs_headless(void);
int test_scripted_key_edges(void);
int test_scripted_input_reaches_pipeline(void);
int test_scripted_single_tap_does_not_run_batter(void);
int test_scripted_double_tap_runs_batter(void);
int test_scripted_double_tap_before_first_pitch_does_not_run_batter(void);
int test_scripted_slow_second_tap_disarms_settled_runner(void);
int test_scripted_tap_during_the_pitch_waits_for_the_hit(void);
int test_scripted_dare_lead_chord_and_gather_retreat(void);
int test_scripted_pitch_two_pingpongs_strike(void);
int test_scripted_pitch_meter_waits_for_the_batter_to_arrive(void);
int test_scripted_pitch_dropped_aim_releases_leftmost_pitch(void);
int test_scripted_human_pitch_ai_hit_flies(void);
int test_scripted_catching_bar_follows_the_pitch_gesture(void);
int test_scripted_pitch_blocked_until_pitch_rights_reacquired(void);
int test_scripted_pitch_low_ordinary_press_and_honest_target_zone(void);
int test_scripted_throw_hold_release_to_base(void);
int test_scripted_throw_committed_power_stays_on_bar(void);
int test_scripted_throw_focus_loss_finishes_charge(void);
int test_scripted_lukkari_drops_ball_during_koppi_evaluation(void);
int test_scripted_lukkari_can_drop_away_from_plate(void);
int test_scripted_throw_preemptive_hold_and_reaim(void);

// Movement: the human sends a destination, and the engine owns the walk.
int test_scripted_move_held_key_runs_at_run_speed(void);
int test_scripted_move_release_leaves_him_where_he_is(void);
int test_scripted_move_loose_ball_ignores_direction_and_leave_works(void);
int test_scripted_move_waits_while_the_pitch_is_on(void);
int test_scripted_the_receiver_of_a_throw_is_in_your_hands(void);
int test_scripted_formation_toggle_shifts_to_edges_and_back(void);
int test_scripted_formation_directional_shifts_keep_pitcher_still(void);

// Batting: the human's cursor over the legal batters, and held keys that become an aim.
int test_scripted_aim_key_walks_the_batter_and_release_stops_him(void);
int test_scripted_batter_cursor_offers_only_legal_players(void);
int test_scripted_aim_leaves_no_interpolation_gap_when_it_stops(void);

// The human swing: the meter that arms on the windup, the one that fits inside the flight, the
// withdrawal, and silence.
int test_scripted_swing_power_meter_arms_on_the_windup(void);
int test_scripted_swing_elevation_meter_fits_inside_the_flight(void);
int test_scripted_swing_can_be_withdrawn_after_the_power_is_committed(void);
int test_scripted_swing_silence_is_not_a_miss(void);
int test_scripted_swing_gesture_survives_a_declaration_still_in_flight(void);
int test_scripted_swing_power_beat_survives_into_later_pitches(void);
int test_scripted_swing_elevation_marker_always_starts_at_the_extreme(void);
int test_scripted_swing_a_batter_who_declares_nothing_does_not_swing(void);
int test_scripted_swing_committed_power_stays_on_the_bar_until_the_ball_is_up(void);
int test_scripted_swing_withdrawal_reshapes_the_body_mid_motion(void);

// Two pads, one pitch: the four beats interleaved, a frame both sides declare on, and the one
// ClientInputState serving both without the widgets colliding.
int test_scripted_h2h_four_beats_on_one_pitch(void);
int test_scripted_h2h_both_pads_may_declare_on_one_frame(void);
int test_scripted_h2h_one_pads_key_never_moves_the_others_widget(void);
int test_scripted_h2h_the_dance_repeats_across_pitches(void);

// Late-game modes through the real human input path: home-run contest and super inning.
int test_scripted_homerun_contest_pair(void);
int test_scripted_super_inning_walkoff(void);

#endif /* ALL_SCRIPTED_H */
