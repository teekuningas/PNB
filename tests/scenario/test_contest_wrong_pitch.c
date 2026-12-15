#include "scenario_builder.h"
#include "rules_state.h"
#include "intents.h"
#include "intent_channel.h"
#include "world.h"
#include "actions/pitching_system.h"
#include "rules_pure/player_utils.h"
#include "test_helpers.h"
#include "all_scenarios.h"

/*
 * §8 Home-run contest (*kotiutuskilpailu*) wrong-pitch end-to-end scenarios (real pitched balls):
 *   1. 1st wrong pitch gives no offer; 2nd wrong pitch offers free walk to 3rd-base runner;
 *      accepting scores 1 run, walks the runner homeward, blocks zombie pitches during the
 *      HR_PAIR_STATE_DETECTED grace window, and advances cleanly to Pair 1.
 *   2. Declining the 2nd-wrong free walk preserves balls == 2 and keeps the pair alive; a 3rd
 *      wrong pitch immediately awards 2 runs (runner + batter) with zero free-walk offer and
 *      advances cleanly to Pair 1.
 *   3. On a bottom-half trailing-by-1 situation, a 3rd wrong pitch credits BOTH runs (§8
 *      "samalla peliteolla syntyvät muut juoksut hyväksytään"), emits EVENT_DECISIVE_RUN, and
 *      completes END_INNING cleanly.
 */

static ScenarioContext* setup_contest_wrong_pitch_scenario(int inning, int pair_index, int pair_count)
{
    ScenarioContext* ctx = create_scenario();
    Scoreboard* sb = &ctx->state->rules->scoreboard;
    sb->period = 4;
    sb->inning = inning;
    sb->pair_count = pair_count;
    ctx->state->rules->homerun_contest.pair_index = pair_index;

    const int battingTeam = get_batting_team_index(sb);
    for (int i = 0; i < MAX_HOMERUN_PAIRS; i++) {
        sb->teams[battingTeam].batter_runner_indices[0][i] = -1;
        sb->teams[battingTeam].batter_runner_indices[1][i] = -1;
    }
    // Pair 0..4 batters/runners (distinct pairs for Pair 0 -> Pair 1 reset verification).
    sb->teams[battingTeam].batter_runner_indices[0][0] = 1;
    sb->teams[battingTeam].batter_runner_indices[1][0] = 0;
    sb->teams[battingTeam].batter_runner_indices[0][1] = 3;
    sb->teams[battingTeam].batter_runner_indices[1][1] = 2;
    sb->teams[battingTeam].batter_runner_indices[0][4] = 1;
    sb->teams[battingTeam].batter_runner_indices[1][4] = 0;

    setup_batter_at_home(ctx, 1);
    place_runner_at_base(ctx, 0, BASE_THIRD, 0.0f);
    setup_pitcher_ready(ctx);

    initialize_referee_from_physical_state(ctx);
    return ctx;
}

// Throw a real off-plate wrong pitch (direction = +0.5f misses plate) and step until it resolves.
// Returns 1 if the pitch resolved (pitch_in_flight went 1 -> 0), 0 on timeout.
static int throw_real_wrong_pitch(ScenarioContext* ctx, int* saw_offer_during_flight, GameEventType* last_announcement)
{
    MatchSession* m = ctx->state->match;
    GameRulesState* r = ctx->state->rules;

    // Wait for pitcher to hold ball at home (or return it quickly if it rolled a step away).
    for (int w = 0; w < 200; w++) {
        if (pitch_may_begin(m, &r->referee, r->half_inning.strikes, r->half_inning.pitch_rights).allowed) break;
        simulate_frames(ctx, 1);
    }
    if (!pitch_may_begin(m, &r->referee, r->half_inning.strikes, r->half_inning.pitch_rights).allowed) {
        give_ball_to_pitcher(ctx);
        simulate_frames(ctx, 1);
    }

    intent_push(&ctx->state->channels.catching, (IntentMessage){.kind = INTENT_PITCH_POWER, .as.pitch_power = {0.4f}});
    intent_push(&ctx->state->channels.catching, (IntentMessage){.kind = INTENT_PITCH_AIM, .as.pitch_aim = {0.5f}});

    int saw_flight = 0;
    if (saw_offer_during_flight) *saw_offer_during_flight = 0;

    for (int f = 0; f < 300; f++) {
        simulate_frames(ctx, 1);
        if (last_announcement && ctx->state->announcement != EVENT_NONE) {
            *last_announcement = ctx->state->announcement;
        }
        if (m->ball.pitch_in_flight) {
            saw_flight = 1;
        } else if (saw_flight) {
            if (saw_offer_during_flight && m->offers.free_walk) *saw_offer_during_flight = 1;
            return 1;
        }
        if (saw_offer_during_flight && m->offers.free_walk) {
            *saw_offer_during_flight = 1;
        }
    }
    return 0;
}

int test_contest_two_wrong_pitches_accept_scores_one_and_advances_pair(void)
{
    ScenarioContext* ctx = setup_contest_wrong_pitch_scenario(0, 0, 5);
    const int bat = get_batting_team_index(&ctx->state->rules->scoreboard);

    // Pitch 1: wrong pitch -> balls == 1, NEVER offers a free walk.
    int saw_offer_1 = 0;
    ASSERT_EQ(1, throw_real_wrong_pitch(ctx, &saw_offer_1, NULL), "1st wrong pitch must release and resolve");
    ASSERT_EQ(1, ctx->state->rules->half_inning.balls, "balls == 1 after 1st wrong pitch");
    ASSERT_EQ(0, saw_offer_1, "1st wrong pitch must never raise a free-walk offer");
    ASSERT_EQ(0, ctx->state->match->offers.free_walk, "no offer standing after 1st wrong pitch");

    // Pitch 2: wrong pitch -> balls == 2, offers free walk naming 3rd-base runner (player 0).
    ASSERT_EQ(1, throw_real_wrong_pitch(ctx, NULL, NULL), "2nd wrong pitch must release and resolve");
    ASSERT_EQ(2, ctx->state->rules->half_inning.balls, "balls == 2 after 2nd wrong pitch");
    ASSERT_EQ(1, ctx->state->match->offers.free_walk, "2nd wrong pitch raises free-walk offer");
    ASSERT_EQ(0, ctx->state->match->free_walk.runner, "offer names 3rd-base runner");
    ASSERT_EQ(BASE_THIRD, (int)ctx->state->match->free_walk.from, "offer is from BASE_THIRD");

    // Accept the free walk.
    intent_push(
        &ctx->state->channels.batting, (IntentMessage){.kind = INTENT_TAKE_FREE_WALK, .as.free_walk = {.accept = 1}}
    );
    simulate_frames(ctx, 1);

    ASSERT_EQ(1, ctx->state->rules->scoreboard.teams[bat].runs, "accepting 2-wrong walk scores 1 run");
    ASSERT_EQ(EVENT_RUN_SCORED, (int)ctx->state->announcement, "accepting emits EVENT_RUN_SCORED");
    ASSERT_EQ(
        PLAYER_STATE_SCORED, (int)ctx->state->match->players[0].batting.presence.state,
        "runner walks homeward as PLAYER_STATE_SCORED"
    );
    ASSERT_EQ(
        HR_PAIR_STATE_DETECTED, (int)ctx->state->rules->referee.next_pair_state,
        "accepting immediately enters HR_PAIR_STATE_DETECTED"
    );

    // Attempt a zombie pitch during the grace window: must be refused by the gate every frame.
    give_ball_to_pitcher(ctx);
    int reset_done = 0;
    for (int f = 0; f < 700; f++) {
        if (ctx->state->rules->referee.next_pair_state == HR_PAIR_STATE_DETECTED) {
            intent_push(
                &ctx->state->channels.catching, (IntentMessage){.kind = INTENT_PITCH_POWER, .as.pitch_power = {0.4f}}
            );
        }
        simulate_frames(ctx, 1);
        if (ctx->state->rules->referee.next_pair_state == HR_PAIR_STATE_DETECTED) {
            ASSERT_EQ(
                CATCHING_ACTION_NONE, (int)ctx->state->match->catching_action.kind,
                "zombie pitch must never begin during HR_PAIR_STATE_DETECTED"
            );
        }
        if (ctx->state->rules->referee.next_pair_state == HR_PAIR_STATE_NONE &&
            ctx->state->rules->homerun_contest.pair_index == 1) {
            reset_done = 1;
            break;
        }
    }

    ASSERT_EQ(1, reset_done, "pair transition completes cleanly to Pair 1");
    ASSERT_EQ(1, ctx->state->rules->scoreboard.teams[bat].runs, "run count stays 1 after pair reset");
    ASSERT_EQ(0, ctx->state->rules->half_inning.balls, "Pair 1 starts with 0 balls");
    ASSERT_EQ(
        PLAYER_STATE_AT_BAT, (int)ctx->state->match->players[3].batting.presence.state,
        "Pair 1 batter (player 3) is seated at home"
    );
    ASSERT_EQ(
        BASE_THIRD, (int)ctx->state->match->players[2].batting.presence.base_id,
        "Pair 1 runner (player 2) is seated on 3rd"
    );

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_contest_decline_second_wrong_then_third_wrong_awards_two_runs(void)
{
    ScenarioContext* ctx = setup_contest_wrong_pitch_scenario(0, 0, 5);
    const int bat = get_batting_team_index(&ctx->state->rules->scoreboard);

    // Pitch 1 & Pitch 2: two wrong pitches -> offer raised.
    ASSERT_EQ(1, throw_real_wrong_pitch(ctx, NULL, NULL), "1st wrong pitch resolves");
    ASSERT_EQ(1, throw_real_wrong_pitch(ctx, NULL, NULL), "2nd wrong pitch resolves");
    ASSERT_EQ(1, ctx->state->match->offers.free_walk, "2nd wrong pitch raises free-walk offer");

    // Decline the 2nd-wrong free walk: keep batting with balls == 2.
    intent_push(
        &ctx->state->channels.batting, (IntentMessage){.kind = INTENT_TAKE_FREE_WALK, .as.free_walk = {.accept = 0}}
    );
    simulate_frames(ctx, 1);

    ASSERT_EQ(0, ctx->state->match->offers.free_walk, "offer closed after decline");
    ASSERT_EQ(2, ctx->state->rules->half_inning.balls, "balls remains 2 after decline");
    ASSERT_EQ(0, ctx->state->rules->scoreboard.teams[bat].runs, "0 runs after decline");

    // Pitch 3: 3rd wrong pitch -> immediate 2 runs, ZERO free-walk offer on any frame, both walk home.
    int saw_offer_3 = 0;
    GameEventType last_ann = EVENT_NONE;
    ASSERT_EQ(1, throw_real_wrong_pitch(ctx, &saw_offer_3, &last_ann), "3rd wrong pitch resolves");

    ASSERT_EQ(0, saw_offer_3, "3rd wrong pitch must NEVER raise a free-walk offer");
    ASSERT_EQ(0, ctx->state->match->offers.free_walk, "no offer standing after 3rd wrong pitch");
    ASSERT_EQ(2, ctx->state->rules->scoreboard.teams[bat].runs, "3rd wrong pitch immediately awards 2 runs");
    ASSERT_EQ(EVENT_TWO_RUNS_SCORED, (int)last_ann, "3rd wrong pitch announces EVENT_TWO_RUNS_SCORED");
    ASSERT_EQ(
        PLAYER_STATE_SCORED, (int)ctx->state->match->players[0].batting.presence.state,
        "runner transitions to PLAYER_STATE_SCORED"
    );
    ASSERT_EQ(
        PLAYER_STATE_SCORED, (int)ctx->state->match->players[1].batting.presence.state,
        "batter transitions to PLAYER_STATE_SCORED"
    );
    ASSERT_EQ(
        2, ctx->state->match->players[1].path.waypoint, "home-plate scoring batter walks straight to home_location"
    );
    ASSERT_EQ(
        HR_PAIR_STATE_DETECTED, (int)ctx->state->rules->referee.next_pair_state,
        "3rd wrong pitch enters HR_PAIR_STATE_DETECTED immediately"
    );

    // Step through dead-ball pair return to Pair 1.
    int reset_done = 0;
    for (int f = 0; f < 700; f++) {
        simulate_frames(ctx, 1);
        if (ctx->state->rules->referee.next_pair_state == HR_PAIR_STATE_NONE &&
            ctx->state->rules->homerun_contest.pair_index == 1) {
            reset_done = 1;
            break;
        }
    }
    ASSERT_EQ(1, reset_done, "3rd wrong pitch transitions cleanly to Pair 1");
    ASSERT_EQ(2, ctx->state->rules->scoreboard.teams[bat].runs, "2 runs preserved after pair reset");
    ASSERT_EQ(0, ctx->state->rules->half_inning.balls, "Pair 1 starts with 0 balls");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}

int test_contest_third_wrong_pitch_walkoff_credits_both_runs_and_ends_match(void)
{
    // Bottom half (inning 1), last pair (4/5), trailing 1-2.
    ScenarioContext* ctx = setup_contest_wrong_pitch_scenario(1, 4, 5);
    Scoreboard* sb = &ctx->state->rules->scoreboard;
    const int bat = get_batting_team_index(sb);
    const int fld = (bat + 1) % 2;
    sb->teams[bat].runs = 1;
    sb->teams[fld].runs = 2;

    // 1st wrong -> 2nd wrong -> decline (chasing 2 runs!) -> 3rd wrong -> walk-off 3-2!
    ASSERT_EQ(1, throw_real_wrong_pitch(ctx, NULL, NULL), "1st wrong pitch resolves");
    ASSERT_EQ(1, throw_real_wrong_pitch(ctx, NULL, NULL), "2nd wrong pitch resolves");
    ASSERT_EQ(1, ctx->state->match->offers.free_walk, "2nd wrong pitch offers free walk");

    intent_push(
        &ctx->state->channels.batting, (IntentMessage){.kind = INTENT_TAKE_FREE_WALK, .as.free_walk = {.accept = 0}}
    );
    simulate_frames(ctx, 1);

    int saw_offer_3 = 0;
    GameEventType last_ann = EVENT_NONE;
    ASSERT_EQ(1, throw_real_wrong_pitch(ctx, &saw_offer_3, &last_ann), "3rd wrong pitch resolves");

    ASSERT_EQ(0, saw_offer_3, "walk-off 3rd wrong pitch never raises an offer");
    ASSERT_EQ(3, sb->teams[bat].runs, "§8: BOTH runs credited on walk-off 3rd wrong pitch (1 -> 3 vs 2)");
    ASSERT_EQ(EVENT_DECISIVE_RUN, (int)last_ann, "walk-off 3rd wrong pitch announces EVENT_DECISIVE_RUN");
    ASSERT_EQ(
        END_INNING_STATE_DETECTED, (int)ctx->state->rules->referee.end_of_inning_state,
        "walk-off 3rd wrong pitch enters END_INNING_STATE_DETECTED"
    );
    ASSERT_EQ(HR_PAIR_STATE_NONE, (int)ctx->state->rules->referee.next_pair_state, "pair state subsumed by walk-off");

    cleanup_scenario(ctx);
    return TEST_PASSED;
}
