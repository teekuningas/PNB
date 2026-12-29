#include "test_helpers.h"
#include "sim_harness.h"
#include "season.h"
#include "awaits_formations.h"
#include <math.h>
#include <stdio.h>

// The Season's other matches score as the game itself plays. Its model scores at two measured rates, the runs a team
// makes in an inning and in a home-run contest (season.h); here the real pipeline plays whole AI-vs-AI matches at every
// period length a Season offers, through the super innings and contests they reach as a Season's matches reach them,
// and the rates it measures must stay near the model's. When the AI changes how much it scores, this fails and names
// the number to measure again.

#define CALIBRATION_FRAME_BUDGET 2000000L
#define CALIBRATION_MAX_STEPS 12
// The samples are a few hundred innings: the measured rate is known to about a sixth, so a model a third off is wrong.
#define RATE_TOLERANCE 0.33f
#define LENGTH_TOLERANCE 0.40f

static const GameConclusion* play_to_the_end(SimGame* g)
{
    for (int step = 0; step < CALIBRATION_MAX_STEPS; step++) {
        if (sim_run_until(g, sim_pred_left_game_screen, CALIBRATION_FRAME_BUDGET) < 0) return NULL;
        if (g->menu.mode == MENU_ENTRY_GAME_OVER) return g->state->game_conclusion;
        if (!sim_advance_period(g)) return NULL;
    }
    return NULL;
}

static int within(float measured, float model, float tolerance)
{
    return fabsf(measured - model) <= tolerance * model;
}

int test_the_seasons_other_matches_score_as_the_game_plays(void)
{
    static const int innings_per_period[3] = {1, 2, 4};
    // Cover every ordered pairing at the shortest length; only a fraction of matches reach a contest.
    static const int matches_per_length[3] = {12 * 11, 16, 8};
    long runs = 0, team_innings = 0, contest_runs = 0, contest_teams = 0;
    int as_the_model = 1;
    for (int len = 0; len < 3; len++) {
        const int innings = innings_per_period[len];
        long period_runs = 0, team_periods = 0;
        for (int m = 0; m < matches_per_length[len]; m++) {
            GameSetup setup;
            const int a = m % 12;
            const int b = (a + 1 + (m * 5) % 11) % 12;
            sim_make_normal_setup(&setup, a, b, CONTROL_AI, CONTROL_AI);
            setup.half_innings_in_period = 2 * innings;
            SimGame* g = sim_create(&setup, 0x5EA50u + (unsigned)(len * 1000 + m) * 7919u);
            ASSERT_NOT_NULL(g, "sim_create returned NULL");
            const GameConclusion* c = play_to_the_end(g);
            ASSERT_NOT_NULL(c, "a calibration match did not finish");
            const long regulation =
                game_record_completed_runs(&c->record, 0, 0) + game_record_completed_runs(&c->record, 0, 1) +
                game_record_completed_runs(&c->record, 1, 0) + game_record_completed_runs(&c->record, 1, 1);
            period_runs += regulation;
            team_periods += 4;
            runs += regulation;
            team_innings += 4L * innings;
            if (c->final_period >= 2) { // a super inning was played: one inning a team
                runs += game_record_completed_runs(&c->record, 2, 0) + game_record_completed_runs(&c->record, 2, 1);
                team_innings += 2;
            }
            if (c->final_period >= 3) { // a home-run contest decided it
                contest_runs +=
                    game_record_completed_runs(&c->record, 3, 0) + game_record_completed_runs(&c->record, 3, 1);
                contest_teams += 2;
            }
            sim_destroy(g);
        }
        const float measured = (float)period_runs / (float)team_periods;
        const float model = SEASON_RUNS_PER_TEAM_INNING * (float)innings;
        printf("    %d-inning periods: %.2f runs a team a period, the Season's model %.2f\n", innings, measured, model);
        const int length_agrees = within(measured, model, LENGTH_TOLERANCE);
        as_the_model = as_the_model && length_agrees;
        ASSERT(SCORING_AWAITS_FORMATIONS || length_agrees, "a period's runs grow with its innings as the game's do");
    }
    const float rate = (float)runs / (float)team_innings;
    printf(
        "    the game: %.3f runs a team an inning over %ld team-innings, the Season's model %.3f\n", rate, team_innings,
        SEASON_RUNS_PER_TEAM_INNING
    );
    const int inning_agrees = within(rate, SEASON_RUNS_PER_TEAM_INNING, RATE_TOLERANCE);
    as_the_model = as_the_model && inning_agrees;
    ASSERT(SCORING_AWAITS_FORMATIONS || inning_agrees, "the Season scores an inning as the game does");

    printf("    contests reached: %ld\n", contest_teams / 2);
    ASSERT(
        SCORING_AWAITS_FORMATIONS || contest_teams >= 24,
        "enough of the matches went to a home-run contest to measure one"
    );
    const float contest = contest_teams ? (float)contest_runs / (float)contest_teams : 0.0f;
    printf(
        "    the game: %.2f runs a team a contest, the Season's model %.2f\n", contest, SEASON_RUNS_PER_TEAM_CONTEST
    );
    const int contest_agrees = within(contest, SEASON_RUNS_PER_TEAM_CONTEST, RATE_TOLERANCE);
    as_the_model = as_the_model && contest_agrees;
    ASSERT(SCORING_AWAITS_FORMATIONS || contest_agrees, "the Season scores a contest as the game does");
    if (SCORING_AWAITS_FORMATIONS) {
        printf("    WAITING FOR THE FORMATIONS: the game does not score as the Season's model yet\n");
        ASSERT(!as_the_model, "the game scores as the Season's model again: see awaits_formations.h");
    }
    return TEST_PASSED;
}
