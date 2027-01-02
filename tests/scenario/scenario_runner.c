#include "test_helpers.h"
#include <stdio.h>
#include "all_scenarios.h"

#include <string.h>

int tests_run = 0;
int tests_failed = 0;

static void run_scenario_tests(void)
{
    printf("Running Scenario Tests (Full-Game Simulations)...\n");
    RUN_TEST(test_runner_scores_from_third);
    RUN_TEST(test_normal_walkoff_run_announces_decisive_run_and_walks_to_home_circle);
    RUN_TEST(test_batter_forced_out_at_first);
    RUN_TEST(test_fly_ball_runner_wounded);
    RUN_TEST(test_koppi_held_two_bases_ahead_wounds_the_arriving_runner);
    RUN_TEST(test_runner_chain_reaction_no_catch);
    RUN_TEST(test_fly_ball_double_wound);
    RUN_TEST(test_fly_ball_double_wound_late_arrival);
    RUN_TEST(test_out_of_bounds_reset);
    RUN_TEST(test_batter_may_leave_home_after_foul_reset);
    RUN_TEST(test_pitching_strike);
    RUN_TEST(test_pitching_ball);
    RUN_TEST(test_free_walk_resolution);
    RUN_TEST(test_free_walk_is_not_offered_to_nobody);
    RUN_TEST(test_free_walk_offered_to_running_batter_from_home);
    RUN_TEST(test_free_walk_skips_player_out_or_scored_on_ball_frame);
    RUN_TEST(test_free_walk_from_third_walkoff_announces_decisive_run_and_walks_home);
    RUN_TEST(test_free_walk_preserves_balls_for_consecutive_wrong_pitches);
    RUN_TEST(test_free_walk_accepted_on_the_way_walks_on_through_its_base);
    RUN_TEST(test_free_walk_offer_closes_when_runner_reaches_target_base_on_own);
    RUN_TEST(test_second_vaara_protects_third_base_runner_from_burn_at_home);
    RUN_TEST(test_off_field_wrong_pitch_grants_immediate_free_walk_with_runners);
    RUN_TEST(test_empty_field_three_wrong_pitches_walks_to_second_and_scores_last_batter);
    RUN_TEST(test_poised_pitcher_burns_fast_batter_stealing_under_low_pitch);
    RUN_TEST(test_run_of_honor);
    RUN_TEST(test_run_arrival_before_ball_lands);
    RUN_TEST(test_run_arrival_before_catch);
    RUN_TEST(test_fly_ball_out_and_wound);
    RUN_TEST(test_fly_ball_early_arrival);
    RUN_TEST(test_burnt_player_bats_again);
    RUN_TEST(test_last_batter_ends_half_inning);
    RUN_TEST(test_scoreless_lap_of_the_order_ends_half_inning);
    RUN_TEST(test_joker_opening_does_not_take_the_turn);
    RUN_TEST(test_batter_retreats_to_home_on_koppi);
    RUN_TEST(test_batter_retreat_closes_stale_seat_offer);
    RUN_TEST(test_strike_three_batter_cannot_retreat_to_at_bat);
    RUN_TEST(test_contest_first_strike_foul_resumes_same_pair);
    RUN_TEST(test_contest_third_strike_foul_advances_pair_cleanly);
    RUN_TEST(test_kotipesakoppi_wounds_off_base_runner);
    RUN_TEST(test_close_infield_koppi_within_15_units_of_lukkari);
    RUN_TEST(test_koppi_followed_by_bounced_throw_still_wounds_runner);
    RUN_TEST(test_pitch_rights_requires_home_base_home_round_trip);
    RUN_TEST(test_pitch_rights_earned_during_bunt_putout_survives_next_batter);
    RUN_TEST(test_pitch_rights_preserved_on_early_foul_and_revoked_on_third_strike_foul);
    RUN_TEST(test_general_overtaking_on_second_base);
    RUN_TEST(test_run_of_honor_overtaking_retires_batter_cleanly);
    RUN_TEST(test_run_of_honor_overtaking_pending_retires_on_fair_landing);
    RUN_TEST(test_earlier_pitch_run_of_honor_runner_displaced_normally);
    RUN_TEST(test_contest_two_wrong_pitches_accept_scores_one_and_advances_pair);
    RUN_TEST(test_contest_decline_second_wrong_then_third_wrong_awards_two_runs);
    RUN_TEST(test_contest_third_wrong_pitch_walkoff_credits_both_runs_and_ends_match);
}

int main(int argc, char* argv[])
{
    printf("========================================\n");
    printf("PNB Scenario Test Suite\n");
    printf("========================================\n\n");

    run_scenario_tests();

    printf("\n========================================\n");
    printf("Tests run: %d\n", tests_run);
    printf("Tests failed: %d\n", tests_failed);
    printf("========================================\n");

    return tests_failed;
}
