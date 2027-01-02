#ifndef ALL_SCENARIOS_H
#define ALL_SCENARIOS_H

int test_runner_scores_from_third(void);
int test_normal_walkoff_run_announces_decisive_run_and_walks_to_home_circle(void);
int test_batter_forced_out_at_first(void);
int test_fly_ball_runner_wounded(void);
int test_koppi_held_two_bases_ahead_wounds_the_arriving_runner(void); // §36: no burn from a ball two bases ahead
int test_runner_chain_reaction_no_catch(void);
int test_fly_ball_double_wound(void);
int test_fly_ball_double_wound_late_arrival(void);
int test_out_of_bounds_reset(void);
int test_batter_may_leave_home_after_foul_reset(void);
int test_pitching_strike(void);
int test_pitching_ball(void);
int test_free_walk_resolution(void);
int test_free_walk_is_not_offered_to_nobody(void); // §26 — an offer names a player, or there is none
int test_free_walk_offered_to_running_batter_from_home(void); // §26+§32 — running batter off home gets 1-ball walk
int test_free_walk_skips_player_out_or_scored_on_ball_frame(void); // ENFORCE order — OUT/SCORED excluded on BALL tick
int test_free_walk_from_third_walkoff_announces_decisive_run_and_walks_home(
    void
); // 3rd-base free walk walk-off emits EVENT_DECISIVE_RUN and walks homeward
int test_free_walk_preserves_balls_for_consecutive_wrong_pitches(
    void
); // §26 — accepting 2-wrong walk keeps balls so 3rd wrong pitch walks again
int test_free_walk_accepted_on_the_way_walks_on_through_its_base(void); // §26/§39 — walk re-offered en route
int test_free_walk_offer_closes_when_runner_reaches_target_base_on_own(
    void
); // obsolete offer withdraws once runner reaches target base safely
int test_second_vaara_protects_third_base_runner_from_burn_at_home(
    void
); // §39 — 2nd väärä free-walk offer/accept protects R3 from burn at home
int test_off_field_wrong_pitch_grants_immediate_free_walk_with_runners(
    void
); // §26 — wrong pitch landing outside playing area walks lead runner on ball 1
int test_empty_field_three_wrong_pitches_walks_to_second_and_scores_last_batter(
    void
); // §26/§39 — 3 wrong on empty field -> 2nd base (via 1st) or immediate run for last batter
int test_poised_pitcher_burns_fast_batter_stealing_under_low_pitch(
    void
); // pitcher poise: low pitch burns speed-5 steal to 1st; full tolppa stays stealable
int test_run_of_honor(void); // §42 Kunniajuoksu (Run of Honor)
int test_run_arrival_before_ball_lands(void); // Regression test for "Lost Run" bug
int test_run_arrival_before_catch(void); // Pending run voided by catch
int test_fly_ball_out_and_wound(void); // Fly ball OUT + wound scenario
int test_fly_ball_early_arrival(void); // Batter arrives at base before catch
int test_burnt_player_bats_again(void); // A burnt player keeps their place in the batting order
int test_last_batter_ends_half_inning(void); // §12(3) — the side change keys on the viimeinen lyöjä
int test_scoreless_lap_of_the_order_ends_half_inning(void); // §12(2) — one lap of the order, not a pool
int test_joker_opening_does_not_take_the_turn(void); // §7/§12(2) — a joker opener is not the turn's opener
int test_batter_retreats_to_home_on_koppi(void); // Safe home retreat on koppi restores AT_BAT and readiness
int test_batter_retreat_closes_stale_seat_offer(void); // Safe home retreat closes an already-open seat offer
int test_strike_three_batter_cannot_retreat_to_at_bat(void); // §18(1)/§34 — strike-3 batter cannot retreat to AT_BAT
int test_contest_first_strike_foul_resumes_same_pair(void); // 1st-strike foul in contest restores same pair
int test_contest_third_strike_foul_advances_pair_cleanly(
    void
); // 3rd-strike foul advances pair without teleporting batter
int test_kotipesakoppi_wounds_off_base_runner(void); // §30/§36 — lukkari catches home pop-up and wounds off-base runner
int test_close_infield_koppi_within_15_units_of_lukkari(void); // §30/§36 — fielder <15u from lukkari catches fly ball
int test_koppi_followed_by_bounced_throw_still_wounds_runner(void); // §30/§36 — bounced throw never cancels koppi
int test_pitch_rights_requires_home_base_home_round_trip(void); // §24 — strict Home -> Field Base -> Home round-trip
int test_pitch_rights_earned_during_bunt_putout_survives_next_batter(void); // §24 — Home -> 1st -> Home before Batter 2
int test_pitch_rights_preserved_on_early_foul_and_revoked_on_third_strike_foul(void); // §24 — foul resets
int test_general_overtaking_on_second_base(void); // §20 — overtaken runner arriving last holds 2nd safety
int test_run_of_honor_overtaking_retires_batter_cleanly(void); // §42 — displaced run-of-honor batter retires cleanly
int test_run_of_honor_overtaking_pending_retires_on_fair_landing(
    void
); // §42 — displaced pending run-of-honor retires on fair landing
int test_earlier_pitch_run_of_honor_runner_displaced_normally(void); // §42/§20 — earlier-pitch runner on 3rd runs home
int test_contest_two_wrong_pitches_accept_scores_one_and_advances_pair(void); // §8 — 2 wrong -> accept 1 run, pair ends
int test_contest_decline_second_wrong_then_third_wrong_awards_two_runs(void); // §8 — decline 2nd, 3rd -> auto 2 runs
int test_contest_third_wrong_pitch_walkoff_credits_both_runs_and_ends_match(void); // §8 — walk-off 3rd wrong -> 2 runs

#endif // ALL_SCENARIOS_H