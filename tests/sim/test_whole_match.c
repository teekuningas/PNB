#include "test_helpers.h"
#include "sim_harness.h"
#include "sim_observers.h"
#include "rules_pure/player_utils.h"
#include "rules_pure/rules_batting_order.h"
#include <stdio.h>

// Whole-match simulation proof: play full AI-vs-AI matches across every period boundary —
// Period 0 -> Period 1 -> optional Super Inning -> optional Home-Run Contest (and extra rounds)
// -> MENU_ENTRY_GAME_OVER — verifying that:
//   1. No match stalls or trips a state-validator or progress invariant across any transition.
//   2. Joker resources, batting orders, and contest pair counters reset cleanly at every boundary.
//   3. The sweep exercises 2-period finishes, Super Inning, and Home-Run Contest paths.
//   4. GameConclusion matches Scoreboard and pesäpallo's match-winner rules.

#define PERIOD_FRAME_BUDGET 120000L
#define MAX_PERIOD_STEPS 16

static int expected_match_winner(const GameConclusion* c)
{
    int t0p0 = c->period0_runs[0], t1p0 = c->period0_runs[1];
    int t0p1 = c->period1_runs[0], t1p1 = c->period1_runs[1];

    if (t0p0 >= t1p0 && t0p1 >= t1p1 && (t0p0 != t1p0 || t0p1 != t1p1)) return 0;
    if (t0p0 <= t1p0 && t0p1 <= t1p1 && (t0p0 != t1p0 || t0p1 != t1p1)) return 1;

    if (c->period2_runs[0] > c->period2_runs[1]) return 0;
    if (c->period2_runs[1] > c->period2_runs[0]) return 1;

    if (c->period3_runs[0] > c->period3_runs[1]) return 0;
    if (c->period3_runs[1] > c->period3_runs[0]) return 1;

    return -1;
}

typedef struct {
    int reached_inter_period;
    int reached_super_inning;
    int reached_homerun_contest;
    int contest_rounds;
    long total_frames;
} WholeMatchStats;

static int play_whole_match(unsigned int seed, int half_innings_in_period, WholeMatchStats* stats)
{
    GameSetup setup;
    sim_make_normal_setup(&setup, 0, 1, CONTROL_AI, CONTROL_AI);
    setup.half_innings_in_period = half_innings_in_period;

    SimGame* g = sim_create(&setup, seed);
    if (!g) return 0;

    InvariantObserver inv;
    invariant_observer_init(&inv, 3000L);
    sim_attach(g, invariant_observer_hook, &inv);

    *stats = (WholeMatchStats){0};

    int steps = 0;
    while (steps < MAX_PERIOD_STEPS) {
        steps++;
        long ran = sim_run_until(g, sim_pred_left_game_screen, PERIOD_FRAME_BUDGET);
        if (ran < 0 || g->failed || g->state->screen != SCREEN_MAIN_MENU) {
            printf("    [FAIL] seed=0x%08x step=%d failed=%d reason=%s\n", seed, steps, g->failed, g->fail_reason);
            sim_destroy(g);
            return 0;
        }

        if (g->menu.mode == MENU_ENTRY_GAME_OVER) {
            break;
        }

        if (g->menu.mode == MENU_ENTRY_INTER_PERIOD) {
            stats->reached_inter_period = 1;
        } else if (g->menu.mode == MENU_ENTRY_SUPER_INNING) {
            stats->reached_super_inning = 1;
        } else if (g->menu.mode == MENU_ENTRY_HOMERUN_CONTEST) {
            stats->reached_homerun_contest = 1;
            stats->contest_rounds++;
        } else {
            printf("    [FAIL] seed=0x%08x unexpected menu mode %d\n", seed, (int)g->menu.mode);
            sim_destroy(g);
            return 0;
        }

        if (!sim_advance_period(g)) {
            printf("    [FAIL] seed=0x%08x sim_advance_period failed\n", seed);
            sim_destroy(g);
            return 0;
        }

        // Verify post-transition reset invariants across the period boundary.
        const GameRulesState* r = g->state->rules;
        if (r->half_inning.jokers_left != JOKER_COUNT) {
            printf("    [FAIL] seed=0x%08x jokers_left=%d after period resume\n", seed, r->half_inning.jokers_left);
            sim_destroy(g);
            return 0;
        }
        if (r->scoreboard.period < 4) {
            int jokers[JOKER_COUNT];
            batting_team_jokers(&r->scoreboard, jokers);
            for (int j = 0; j < JOKER_COUNT; j++) {
                if (g->state->match->players[jokers[j]].batting.joker != JOKER_AVAILABLE) {
                    printf(
                        "    [FAIL] seed=0x%08x joker %d not JOKER_AVAILABLE after period resume\n", seed, jokers[j]
                    );
                    sim_destroy(g);
                    return 0;
                }
            }
            if (r->scoreboard.teams[0].batter_order_index != 0 || r->scoreboard.teams[1].batter_order_index != 0) {
                printf("    [FAIL] seed=0x%08x batter_order_index not reset after period resume\n", seed);
                sim_destroy(g);
                return 0;
            }
        } else {
            int expected_pairs = (r->scoreboard.period == 4) ? 5 : 3;
            if (r->homerun_contest.pair_index != 0 || r->scoreboard.pair_count != expected_pairs) {
                printf(
                    "    [FAIL] seed=0x%08x contest setup mismatch pair_index=%d pair_count=%d (expected %d)\n", seed,
                    r->homerun_contest.pair_index, r->scoreboard.pair_count, expected_pairs
                );
                sim_destroy(g);
                return 0;
            }
        }
    }

    int ok = 1;
    if (g->menu.mode != MENU_ENTRY_GAME_OVER) {
        printf("    [FAIL] seed=0x%08x did not reach GAME_OVER within %d periods\n", seed, MAX_PERIOD_STEPS);
        ok = 0;
    } else {
        const GameConclusion* c = g->state->game_conclusion;
        const Scoreboard* sb = &g->state->rules->scoreboard;
        if (c->period0_runs[0] != sb->teams[0].period0_runs || c->period0_runs[1] != sb->teams[1].period0_runs ||
            c->period1_runs[0] != sb->teams[0].period1_runs || c->period1_runs[1] != sb->teams[1].period1_runs ||
            c->period2_runs[0] != sb->teams[0].period2_runs || c->period2_runs[1] != sb->teams[1].period2_runs ||
            c->period3_runs[0] != sb->teams[0].period3_runs || c->period3_runs[1] != sb->teams[1].period3_runs) {
            printf("    [FAIL] seed=0x%08x GameConclusion disagrees with Scoreboard\n", seed);
            ok = 0;
        }
        int expected_winner = expected_match_winner(c);
        if (expected_winner != c->winner) {
            printf(
                "    [FAIL] seed=0x%08x winner=%d expected=%d (P1 %d-%d, P2 %d-%d, S %d-%d, HR %d-%d)\n", seed,
                c->winner, expected_winner, c->period0_runs[0], c->period0_runs[1], c->period1_runs[0],
                c->period1_runs[1], c->period2_runs[0], c->period2_runs[1], c->period3_runs[0], c->period3_runs[1]
            );
            ok = 0;
        }
    }

    stats->total_frames = g->frame;
    sim_destroy(g);
    return ok;
}

int test_whole_match_crosses_all_period_boundaries(void)
{
    int two_period_finishes = 0;
    int super_inning_matches = 0;
    int contest_matches = 0;
    long total_frames = 0;

    // 16 short-period matches (2 half-innings/period = 1 full inning per period): fast enough to
    // sweep broadly and reliably hit 2-period finishes, Super Inning, and Home-Run Contest.
    for (unsigned int s = 0; s < 16; s++) {
        WholeMatchStats st;
        ASSERT(play_whole_match(0x20260000u + s, 2, &st), "every short-period whole match must complete cleanly");
        ASSERT_EQ(1, st.reached_inter_period, "every whole match crosses at least Period 0 -> Period 1");
        if (!st.reached_super_inning) two_period_finishes++;
        if (st.reached_super_inning) super_inning_matches++;
        if (st.reached_homerun_contest) contest_matches++;
        total_frames += st.total_frames;
    }

    // Also play 2 full-length matches (4 half-innings/period = standard 2 innings/period).
    for (unsigned int s = 0; s < 2; s++) {
        WholeMatchStats st;
        ASSERT(play_whole_match(0x40400000u + s, 4, &st), "standard 4-half-inning whole match must complete cleanly");
        ASSERT_EQ(1, st.reached_inter_period, "standard match crosses Period 0 -> Period 1");
        if (!st.reached_super_inning) two_period_finishes++;
        if (st.reached_super_inning) super_inning_matches++;
        if (st.reached_homerun_contest) contest_matches++;
        total_frames += st.total_frames;
    }

    printf(
        "    whole matches=18 (2-period=%d super=%d contest=%d) total_frames=%ld\n", two_period_finishes,
        super_inning_matches, contest_matches, total_frames
    );

    ASSERT(two_period_finishes > 0, "whole-match sweep must exercise direct 2-period finishes");
    ASSERT(super_inning_matches > 0, "whole-match sweep must exercise Period 1 -> Super Inning");
    ASSERT(contest_matches > 0, "whole-match sweep must exercise Super Inning -> Home-Run Contest");
    return TEST_PASSED;
}
