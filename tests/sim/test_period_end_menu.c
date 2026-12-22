#include <string.h>
#include "test_helpers.h"
#include "intent_channel.h"
#include "sim_harness.h"
#include "fixtures.h" // src/include/fixtures.h — GameSetup factories
#include "menu_types.h"

/**
 * A period's end opens the menu its transition calls for.
 *
 * ENFORCE only says that the game screen is done and which transition finished it (ConsolidationOutput);
 * the session turns that into the menu to open. That routing crosses the engine↔session boundary, and
 * the golden traces cannot see it — they stop on the frame the game screen is left — so it is held here,
 * by playing a real AI-vs-AI game of each mode to the end of its period:
 *
 *   - a normal game's first period ends into the between-periods menu, whatever the score;
 *   - a super inning ends into the home-run contest if it is still tied, into the game-over screen if not;
 *   - a contest round ends into another round if still tied, into the game-over screen if not;
 *   - and a game-over names the leader as the winner (GameConclusion, which ENFORCE still writes).
 */

#define PERIOD_BUDGET 120000L

static int play_to_the_period_end(SimGame* g)
{
    for (long i = 0; i < PERIOD_BUDGET; i++) {
        if (!sim_tick(g)) break;
    }
    return !g->failed && g->state->screen == SCREEN_MAIN_MENU;
}

// The referee files a finished period's runs into that period's own field and zeroes the running count
// (the contest's rounds accumulate), so the score that decided the period is read from there.
static int super_inning_runs(const SimGame* g, int t)
{
    return game_record_completed_runs(&g->state->rules->record, 2, t);
}
static int contest_runs(const SimGame* g, int t)
{
    return game_record_completed_runs(&g->state->rules->record, 3, t);
}

// Either the period was tied and the next menu continues the game, or it was not, and the game-over
// screen opens with the leader as the winner.
static int ends_as_its_score_says(const SimGame* g, int (*runs)(const SimGame*, int))
{
    int a = runs(g, 0), b = runs(g, 1);
    if (a == b) return g->menu.mode == MENU_ENTRY_HOMERUN_CONTEST;
    return g->menu.mode == MENU_ENTRY_GAME_OVER && g->state->game_conclusion->winner == (a > b ? 0 : 1);
}

int test_a_period_end_opens_the_menu_its_transition_calls_for(void)
{
    GameSetup setup;

    sim_make_normal_setup(&setup, 0, 1, CONTROL_AI, CONTROL_AI);
    SimGame* g = sim_create(&setup, 0x1234ABCDu);
    ASSERT_TRUE(play_to_the_period_end(g), "the normal game reaches the end of its first period cleanly");
    ASSERT_EQ(MENU_ENTRY_INTER_PERIOD, g->menu.mode, "the first period ends into the between-periods menu");
    sim_destroy(g);

    fixture_create_super_inning(&setup, 0, 1, CONTROL_AI, CONTROL_AI);
    g = sim_create(&setup, 0x50500000u);
    ASSERT_TRUE(play_to_the_period_end(g), "the super inning reaches its end cleanly");
    ASSERT_TRUE(
        ends_as_its_score_says(g, super_inning_runs),
        "a super inning ends into the contest if tied, into the game-over screen (and its winner) if not"
    );
    sim_destroy(g);

    fixture_create_homerun_contest(&setup, 0, 1, CONTROL_AI, CONTROL_AI);
    g = sim_create(&setup, 0x48520000u);
    ASSERT_TRUE(play_to_the_period_end(g), "the contest round reaches its end cleanly");
    ASSERT_TRUE(
        ends_as_its_score_says(g, contest_runs),
        "a contest round ends into another round if tied, into the game-over screen (and its winner) if not"
    );
    sim_destroy(g);

    return TEST_PASSED;
}

/**
 * A phase's last walk skipped is that walk walked, from wherever real play leaves the bodies and the ball: at a break
 * and at a match's end, whenever the skip comes, both reach the byte-identical World and the same menu. The ball a
 * fielder has just caught on the run is what a constructed World does not think of.
 */
int test_a_closing_walk_skipped_is_the_walk_walked(void)
{
    static const long SKIP_AFTER[] = {0, 1, 2, 5, 12, 40, 150, 400, 900};
    enum { SKIPS = sizeof(SKIP_AFTER) / sizeof(SKIP_AFTER[0]) };
    static SimWorldCapture before[SKIPS];
    static SimWorldCapture walked;
    int breaks = 0, match_ends = 0;

    for (unsigned int seed = 0; seed < 12; seed++) {
        GameSetup setup;
        if (seed % 2 == 0) {
            sim_make_normal_setup(&setup, 0, 1, CONTROL_AI, CONTROL_AI);
        } else {
            fixture_create_homerun_contest(&setup, 0, 1, CONTROL_AI, CONTROL_AI);
        }
        SimGame* g = sim_create(&setup, 0x5C1B0000u + seed);
        const MatchSession* m = g->state->match;
        int asked = 0;
        long walking = 0;
        for (long i = 0; i < PERIOD_BUDGET; i++) {
            if (return_closes_phase(m->return_play.kind)) {
                if (asked < SKIPS && walking == SKIP_AFTER[asked]) sim_capture_world(&before[asked++], g);
                walking++;
            }
            if (!sim_tick(g)) break;
        }
        ASSERT_TRUE(!g->failed && g->state->screen == SCREEN_MAIN_MENU, "the phase is walked to its end cleanly");
        ASSERT_TRUE(asked >= SKIPS - 1, "and the walk is long enough to be skipped at every stage");
        if (m->return_play.kind == RETURN_BREAK_EXIT) breaks++;
        if (m->return_play.kind == RETURN_MATCH_END) match_ends++;
        sim_capture_world(&walked, g);

        for (int k = 0; k < asked; k++) {
            sim_restore_world(&before[k], g);
            g->state->screen = SCREEN_GAME;
            g->state->change_screen = 0;
            intent_push(&g->state->channels.batting, (IntentMessage){.kind = INTENT_SKIP_RETURN});
            sim_tick(g);
            ASSERT_EQ(SCREEN_MAIN_MENU, g->state->screen, "a skip ends the phase at once");
            ASSERT_EQ(walked.menu.mode, g->menu.mode, "and opens the menu the walk opens");
            ASSERT_TRUE(memcmp(&walked.match, m, sizeof(MatchSession)) == 0, "with every body and the ball the same");
            ASSERT_TRUE(
                memcmp(&walked.rules, g->state->rules, sizeof(GameRulesState)) == 0, "and the same rules state"
            );
        }
        sim_destroy(g);
    }
    ASSERT_TRUE(breaks > 0 && match_ends > 0, "both ways a phase closes are played");
    return TEST_PASSED;
}
